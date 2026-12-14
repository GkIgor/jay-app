#pragma once

#include <QtQml/qqmlregistration.h>

#include <QObject>
#include <QThread>
#include <QVariantList>
#include <QVariantMap>

namespace jay {

class ConnectionModel : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("The application owns the connection model.")
  Q_PROPERTY(State state READ state NOTIFY stateChanged FINAL)
  Q_PROPERTY(bool chatLatencySupported READ chatLatencySupported NOTIFY
                 stateChanged FINAL)

 public:
  enum State { Idle, Connecting, Registering, Connected, Unavailable };
  Q_ENUM(State)

  explicit ConnectionModel(QObject* parent = nullptr);
  ~ConnectionModel() override;
  State state() const;
  bool chatLatencySupported() const;
  Q_INVOKABLE void reconnect();

 signals:
  void stateChanged();
  void connectionRequested();
  Q_INVOKABLE void chatListRequested();
  void chatsLoaded(const QVariantList& chats);
  void chatListFailed();
  Q_INVOKABLE void newChatRequested(const QString& title);
  void chatCreated(const QString& id, const QString& title);
  void chatCreateFailed(bool uncertain);
  Q_INVOKABLE void historyRequested(const QString& chatId, int cursor);
  Q_INVOKABLE void messageRequested(const QString& chatId,
                                    const QString& content,
                                    const QString& token);
  Q_INVOKABLE void replyRequested(const QString& chatId, const QString& token,
                                  bool retry);
  Q_INVOKABLE void latencyReportRequested(const QVariantMap& report);
  void messagesLoaded(const QString& chatId, const QVariantList& messages,
                      bool hasMore, int cursor);
  void chatOperationFailed(const QString& chatId, bool uncertain);
  void messageCreated(const QString& chatId, const QVariantMap& message);
  void chatProcessed(const QString& chatId, const QVariantMap& message);

 private:
  void setState(State state);

  State state_ = Idle;
  bool chatLatencySupported_ = false;
  QThread ipcThread_;
};

}  // namespace jay
