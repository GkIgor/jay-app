#include "connection_model.h"

#include <QLoggingCategory>

#include "../../infrastructure/ipc/daemon_session.h"

namespace jay {

Q_LOGGING_CATEGORY(connectionLog, "jay.connection", QtWarningMsg)

ConnectionModel::ConnectionModel(QObject* parent) : QObject(parent) {
  auto* session = new ipc::DaemonSession;
  session->moveToThread(&ipcThread_);
  connect(&ipcThread_, &QThread::finished, session, &QObject::deleteLater);
  connect(this, &ConnectionModel::connectionRequested, session,
          &ipc::DaemonSession::open, Qt::QueuedConnection);
  connect(
      session, &ipc::DaemonSession::connecting, this,
      [this] { setState(Connecting); }, Qt::QueuedConnection);
  connect(
      session, &ipc::DaemonSession::registering, this,
      [this] { setState(Registering); }, Qt::QueuedConnection);
  connect(
      session, &ipc::DaemonSession::ready, this,
      [this](bool chatLatency) {
        chatLatencySupported_ = chatLatency;
        setState(Connected);
      },
      Qt::QueuedConnection);
  connect(
      session, &ipc::DaemonSession::unavailable, this,
      [this] {
        chatLatencySupported_ = false;
        setState(Unavailable);
      },
      Qt::QueuedConnection);
  connect(this, &ConnectionModel::chatListRequested, session,
          &ipc::DaemonSession::listChats, Qt::QueuedConnection);
  connect(session, &ipc::DaemonSession::chatsLoaded, this,
          &ConnectionModel::chatsLoaded, Qt::QueuedConnection);
  connect(session, &ipc::DaemonSession::chatListFailed, this,
          &ConnectionModel::chatListFailed, Qt::QueuedConnection);
  connect(this, &ConnectionModel::newChatRequested, session,
          &ipc::DaemonSession::createChat, Qt::QueuedConnection);
  connect(session, &ipc::DaemonSession::chatCreated, this,
          &ConnectionModel::chatCreated, Qt::QueuedConnection);
  connect(session, &ipc::DaemonSession::chatCreateFailed, this,
          &ConnectionModel::chatCreateFailed, Qt::QueuedConnection);
  connect(this, &ConnectionModel::historyRequested, session,
          &ipc::DaemonSession::listMessages, Qt::QueuedConnection);
  connect(this, &ConnectionModel::messageRequested, session,
          &ipc::DaemonSession::createMessage, Qt::QueuedConnection);
  connect(this, &ConnectionModel::replyRequested, session,
          &ipc::DaemonSession::processChat, Qt::QueuedConnection);
  connect(this, &ConnectionModel::latencyReportRequested, session,
          &ipc::DaemonSession::reportChatLatency, Qt::QueuedConnection);
  connect(session, &ipc::DaemonSession::messagesLoaded, this,
          &ConnectionModel::messagesLoaded, Qt::QueuedConnection);
  connect(session, &ipc::DaemonSession::chatOperationFailed, this,
          &ConnectionModel::chatOperationFailed, Qt::QueuedConnection);
  connect(session, &ipc::DaemonSession::messageCreated, this,
          &ConnectionModel::messageCreated, Qt::QueuedConnection);
  connect(session, &ipc::DaemonSession::chatProcessed, this,
          &ConnectionModel::chatProcessed, Qt::QueuedConnection);
  ipcThread_.setObjectName(QStringLiteral("Jay IPC"));
  ipcThread_.start();
}

ConnectionModel::~ConnectionModel() {
  ipcThread_.quit();
  ipcThread_.wait();
}

ConnectionModel::State ConnectionModel::state() const { return state_; }

bool ConnectionModel::chatLatencySupported() const {
  return chatLatencySupported_;
}

void ConnectionModel::reconnect() { emit connectionRequested(); }

void ConnectionModel::setState(State state) {
  if (state_ != state) {
    qCDebug(connectionLog) << "Connection state changed:" << state_ << "->"
                           << state;
    state_ = state;
    emit stateChanged();
  }
}

}  // namespace jay
