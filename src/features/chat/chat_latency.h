#pragma once

#include <QtQml/qqmlregistration.h>

#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QString>
#include <QTimer>
#include <QVariantMap>
#include <chrono>
#include <memory>

namespace jay {

class ChatLatency : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(QString replyId READ replyId NOTIFY replyIdChanged FINAL)
  Q_PROPERTY(bool reporting MEMBER reporting_ FINAL)

 public:
  enum Kind { Send, Retry };
  Q_ENUM(Kind)

  explicit ChatLatency(QObject* parent = nullptr);
  ~ChatLatency() override;

  QString replyId() const;

  Q_INVOKABLE QString start(Kind kind, const QString& chatId, QQuickItem* feed);
  Q_INVOKABLE void saveStarted(const QString& chatId);
  Q_INVOKABLE void saveFinished(const QString& chatId);
  Q_INVOKABLE void generationStarted(const QString& chatId);
  Q_INVOKABLE void generationFinished(const QString& chatId);
  Q_INVOKABLE void replyApplied(const QString& chatId, const QString& replyId);
  Q_INVOKABLE void observeReply(QQuickItem* body, bool matches);
  Q_INVOKABLE void failed(const QString& chatId);
  Q_INVOKABLE void disconnected();
  Q_INVOKABLE void notVisible();
  Q_INVOKABLE void historyReset();

 signals:
  void replyIdChanged();
  void reportReady(const QVariantMap& report);

 private:
  using Clock = std::chrono::steady_clock;
  using Time = Clock::time_point;
  enum class Stage {
    Idle,
    Started,
    Saving,
    Saved,
    Generating,
    Generated,
    Frame
  };

  struct FrameWatch;

  bool at(Stage stage, const QString& chatId) const;
  void finish(const char* outcome);

  Kind kind_ = Send;
  Stage stage_ = Stage::Idle;
  bool reporting_ = false;
  QString token_;
  QString chatId_;
  QString replyId_;
  QPointer<QQuickItem> feed_;
  Time started_;
  Time saveStart_;
  Time saveEnd_;
  Time generationStart_;
  Time generationEnd_;
  QTimer deadline_;
  QMetaObject::Connection windowVisibility_;
  QMetaObject::Connection synchronize_;
  QMetaObject::Connection submit_;
  QMetaObject::Connection report_;
  std::shared_ptr<FrameWatch> frame_;
};

}  // namespace jay
