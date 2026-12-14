#include "daemon_session.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QUuid>

namespace jay::ipc {
namespace {

Q_LOGGING_CATEGORY(sessionLog, "jay.session", QtWarningMsg)
constexpr int kProtocolVersion = 1;
constexpr int kRegisterClient = 100;
constexpr int kCreateChat = 200;
constexpr int kListChats = 204;
constexpr int kCreateMessage = 300;
constexpr int kListMessages = 303;
constexpr int kProcessChat = 350;
constexpr int kReportChatLatency = 351;
constexpr qint64 kMaxLatencyWriteBacklog = 16 * 1024;
constexpr int kHistoryLimit = 30;
constexpr int kInferenceTimeoutMs = 45000;

QVariantMap readMessage(const QJsonObject& object, const QString& chatId) {
  if (object.value("chat_id").toString() != chatId ||
      object.value("id").toString().isEmpty() ||
      object.value("sequence_no").toInt() <= 0 ||
      !object.value("content").isString()) {
    return {};
  }
  return {{"id", object.value("id").toString()},
          {"sequence", object.value("sequence_no").toInt()},
          {"role", object.value("role").toInt()},
          {"content", object.value("content").toString()}};
}
constexpr int kConnectionTimeoutMs = 8000;
constexpr qint64 kMaxResponseBytes = 1024 * 1024;

}  // namespace

DaemonSession::DaemonSession(QObject* parent) : QObject(parent) {
  socket_.setParent(this);
  deadline_.setParent(this);
  socket_.setReadBufferSize(kMaxResponseBytes);
  deadline_.setSingleShot(true);
  connect(&deadline_, &QTimer::timeout, this, [this] {
    qCWarning(sessionLog) << "Daemon operation timed out.";
    fail();
  });
  connect(&socket_, &QLocalSocket::connected, this,
          &DaemonSession::registerClient);
  connect(&socket_, &QLocalSocket::readyRead, this,
          &DaemonSession::readResponses);
  connect(&socket_, &QLocalSocket::disconnected, this, &DaemonSession::fail);
  connect(&socket_, &QLocalSocket::errorOccurred, this,
          [this](QLocalSocket::LocalSocketError error) {
            qCWarning(sessionLog) << "Daemon socket error:" << error;
            fail();
          });
}

DaemonSession::~DaemonSession() {
  disconnect(&socket_, nullptr, this, nullptr);
}

void DaemonSession::open() {
  if (active_) {
    return;
  }

  active_ = true;
  emit connecting();
  deadline_.start(kConnectionTimeoutMs);
  if (!socket_.openDaemon()) {
    fail();
  }
}

void DaemonSession::registerClient() {
  emit registering();
  sendRequest(kRegisterClient,
              {{"client_id", QStringLiteral("client_jay_app")}});
}

void DaemonSession::listChats() {
  if (!registered_ || !requestId_.isEmpty()) {
    emit chatListFailed();
    return;
  }
  sendRequest(kListChats, {{"include_shared", true}});
}

void DaemonSession::createChat(const QString& title) {
  if (!registered_ || !requestId_.isEmpty()) {
    emit chatCreateFailed(false);
    return;
  }
  sendRequest(kCreateChat, {{"title", title}});
}

void DaemonSession::listMessages(const QString& chatId, int cursor) {
  if (!registered_ || !requestId_.isEmpty()) {
    emit chatOperationFailed(chatId, false);
    return;
  }
  requestChatId_ = chatId;
  cursor_ = cursor;
  sendRequest(kListMessages, {{"chat_id", chatId},
                              {"since_sequence_no", cursor},
                              {"limit", kHistoryLimit}});
}

void DaemonSession::createMessage(const QString& chatId, const QString& content,
                                  const QString& token) {
  if (!registered_ || !requestId_.isEmpty()) {
    emit chatOperationFailed(chatId, false);
    return;
  }
  requestChatId_ = chatId;
  sendRequest(kCreateMessage, {{"chat_id", chatId}, {"content", content}},
              token);
}

void DaemonSession::processChat(const QString& chatId, const QString& token,
                                bool retry) {
  if (!registered_ || !requestId_.isEmpty()) {
    emit chatOperationFailed(chatId, false);
    return;
  }
  requestChatId_ = chatId;
  sendRequest(kProcessChat, {{"chat_id", chatId}}, token, retry);
}

QJsonObject requestEnvelope(int type, const QString& requestId,
                            const QJsonObject& payload) {
  const QString clientId = QStringLiteral("client_jay_app");
  return QJsonObject{
      {"protocol_version", kProtocolVersion},
      {"request_id", requestId},
      {"client_id", clientId},
      {"type", type},
      {"payload", payload},
  };
}

void DaemonSession::reportChatLatency(const QVariantMap& report) {
  if (!registered_ || !chatLatencySupported_ ||
      socket_.bytesToWrite() >= kMaxLatencyWriteBacklog) {
    return;
  }

  const auto request = requestEnvelope(
      kReportChatLatency, QUuid::createUuid().toString(QUuid::WithoutBraces),
      QJsonObject::fromVariantMap(report));
  socket_.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
}

void DaemonSession::sendRequest(int type, const QJsonObject& payload,
                                const QString& token, bool retry) {
  requestType_ = type;
  requestId_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
  auto request = requestEnvelope(type, requestId_, payload);
  if (chatLatencySupported_ && !token.isEmpty()) {
    request.insert("chat_latency",
                   QJsonObject{{"token", token}, {"retry", retry}});
  } else {
    qCDebug(sessionLog) << "Sending daemon request:" << type << requestId_;
  }

  const QByteArray frame =
      QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
  if (type != kRegisterClient) {
    deadline_.start(type == kProcessChat ? kInferenceTimeoutMs
                                         : kConnectionTimeoutMs);
  }
  if (socket_.write(frame) != frame.size()) {
    fail();
  }
}

void DaemonSession::readResponses() {
  while (socket_.canReadLine()) {
    const QByteArray frame = socket_.readLine();
    if (requestId_.isEmpty()) {
      continue;
    }

    const auto document = QJsonDocument::fromJson(frame);
    if (!document.isObject()) {
      qCWarning(sessionLog) << "Invalid daemon response.";
      fail();
      return;
    }

    const auto response = document.object();
    if (response.value("request_id").toString() != requestId_) {
      continue;
    }

    const auto status = response.value("status");
    if (response.value("protocol_version") != kProtocolVersion ||
        response.value("type") != requestType_ || !status.isDouble()) {
      fail();
      return;
    }
    if (status != 0) {
      qCWarning(sessionLog)
          << "Daemon request failed, status:" << status.toInt(-1);
      requestFailed();
      continue;
    }

    if (requestType_ == kRegisterClient) {
      requestId_.clear();
      deadline_.stop();
      registered_ = true;
      chatLatencySupported_ =
          response.value("payload").toObject().value("chat_latency").toBool();
      emit ready(chatLatencySupported_);
      continue;
    }

    const auto payload = response.value("payload").toObject();
    const auto chatId = requestChatId_;

    if (requestType_ == kCreateChat) {
      const auto chat = payload.value("chat").toObject();
      const auto id = chat.value("id").toString();
      if (id.isEmpty()) {
        requestFailed(true);
        continue;
      }

      requestId_.clear();
      deadline_.stop();
      emit chatCreated(id, chat.value("title").toString());
    } else if (requestType_ == kListChats) {
      const auto entries = payload.value("chats");
      if (!entries.isArray() && !entries.isNull()) {
        requestFailed();
        continue;
      }

      QVariantList chats;
      for (const auto& entry : entries.toArray()) {
        const auto chat = entry.toObject();
        const auto id = chat.value("id").toString();
        if (!id.isEmpty()) {
          chats.append(QVariantMap{{"id", id},
                                   {"title", chat.value("title").toString()}});
        }
      }

      requestId_.clear();
      deadline_.stop();
      emit chatsLoaded(chats);
    } else if (requestType_ == kListMessages) {
      const auto entries = payload.value("messages");
      const auto more = payload.value("has_more");
      if (payload.value("chat_id").toString() != chatId ||
          (!entries.isArray() && !entries.isNull()) || !more.isBool()) {
        requestFailed();
        continue;
      }

      QVariantList messages;
      int cursor = cursor_;
      bool invalid = false;
      for (const auto& entry : entries.toArray()) {
        const auto message = readMessage(entry.toObject(), chatId);
        const int sequence = message.value("sequence").toInt();
        if (message.isEmpty() || sequence <= cursor) {
          invalid = true;
          break;
        }
        cursor = sequence;
        messages.append(message);
      }

      if (invalid || (more.toBool() && cursor == cursor_)) {
        requestFailed();
        continue;
      }

      requestId_.clear();
      deadline_.stop();
      requestChatId_.clear();
      emit messagesLoaded(chatId, messages, more.toBool(), cursor);
    } else if (requestType_ == kCreateMessage || requestType_ == kProcessChat) {
      const bool create = requestType_ == kCreateMessage;
      const auto message = readMessage(
          payload.value(create ? "created_message" : "processed_message")
              .toObject(),
          chatId);
      if (message.isEmpty()) {
        requestFailed(true);
        continue;
      }

      requestId_.clear();
      deadline_.stop();
      requestChatId_.clear();
      if (create) {
        emit messageCreated(chatId, message);
      } else {
        emit chatProcessed(chatId, message);
      }
    }
  }

  if (socket_.bytesAvailable() >= kMaxResponseBytes) {
    qCWarning(sessionLog) << "Daemon response exceeds the frame limit.";
    fail();
  }
}

void DaemonSession::requestFailed(bool uncertain) {
  if (!registered_) {
    fail();
    return;
  }
  requestId_.clear();
  deadline_.stop();
  if (requestType_ == kListChats) {
    emit chatListFailed();
  } else if (requestType_ == kCreateChat) {
    emit chatCreateFailed(uncertain);
  } else {
    const auto chatId = requestChatId_;
    requestChatId_.clear();
    emit chatOperationFailed(chatId, uncertain);
  }
}

void DaemonSession::fail() {
  if (!active_) {
    return;
  }

  active_ = false;
  const bool pending = registered_ && !requestId_.isEmpty();
  const int type = requestType_;
  const auto chatId = requestChatId_;
  registered_ = false;
  chatLatencySupported_ = false;
  deadline_.stop();
  requestId_.clear();
  requestChatId_.clear();
  socket_.abort();
  emit unavailable();
  if (pending && type == kListChats) {
    emit chatListFailed();
  } else if (pending && type == kCreateChat) {
    emit chatCreateFailed(true);
  } else if (pending) {
    emit chatOperationFailed(chatId,
                             type == kProcessChat || type == kCreateMessage);
  }
}

}  // namespace jay::ipc
