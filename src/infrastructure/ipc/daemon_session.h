#pragma once

#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include "local_socket.h"

namespace jay::ipc {

class DaemonSession final : public QObject {
  Q_OBJECT

 public:
  explicit DaemonSession(QObject* parent = nullptr);
  ~DaemonSession() override;
  void open();
  void listChats();
  void createChat(const QString& title);
  void listMessages(const QString& chatId, int cursor);
  void createMessage(const QString& chatId, const QString& content,
                     const QString& token);
  void processChat(const QString& chatId, const QString& token, bool retry);
  void reportChatLatency(const QVariantMap& report);

 signals:
  void connecting();
  void registering();
  void ready(bool chatLatency);
  void unavailable();
  void chatsLoaded(const QVariantList& chats);
  void chatListFailed();
  void chatCreated(const QString& id, const QString& title);
  void chatCreateFailed(bool uncertain);
  void messagesLoaded(const QString& chatId, const QVariantList& messages,
                      bool hasMore, int cursor);
  void chatOperationFailed(const QString& chatId, bool uncertain);
  void messageCreated(const QString& chatId, const QVariantMap& message);
  void chatProcessed(const QString& chatId, const QVariantMap& message);

 private:
  void registerClient();
  void sendRequest(int type, const QJsonObject& payload,
                   const QString& token = {}, bool retry = false);
  void requestFailed(bool uncertain = false);
  void readResponses();
  void fail();

  QTimer deadline_;
  QString requestId_;
  QString requestChatId_;
  int cursor_ = 0;
  int requestType_ = 0;
  bool registered_ = false;
  bool chatLatencySupported_ = false;
  bool active_ = false;
  LocalSocket socket_;
};

}  // namespace jay::ipc
