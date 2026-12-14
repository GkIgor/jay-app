#include "chat_latency.h"

#include <QLoggingCategory>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalBlocker>
#include <QUuid>
#include <atomic>

namespace jay {
namespace {

Q_LOGGING_CATEGORY(chatLatencyLog, "jay.chat.latency", QtWarningMsg)

constexpr auto attemptLimit = std::chrono::seconds(60);
constexpr auto frameLimit = std::chrono::seconds(2);

bool windowVisible(QQuickWindow* window) {
  return window && window->isExposed() && window->isVisible() &&
         window->visibility() != QWindow::Minimized;
}

bool hasVisibleBody(const QQuickItem* body) {
  if (!body || !body->isVisible()) {
    return false;
  }
  for (auto* item = body; item; item = item->parentItem()) {
    if (item->opacity() == 0) {
      return false;
    }
  }
  return true;
}

qint64 milliseconds(std::chrono::steady_clock::duration duration) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(duration)
      .count();
}

}  // namespace

struct ChatLatency::FrameWatch {
  QPointer<QQuickItem> feed;
  QPointer<QQuickItem> body;
  bool synchronized = false;
  // Zero is pending, -1 is closed, and positive values encode elapsed ns + 1.
  std::atomic<qint64> submission{0};
};

ChatLatency::ChatLatency(QObject* parent) : QObject(parent) {
  deadline_.setSingleShot(true);
  deadline_.setTimerType(Qt::PreciseTimer);
  connect(&deadline_, &QTimer::timeout, this,
          [this] { finish(stage_ == Stage::Frame ? "no_frame" : "timeout"); });
}

ChatLatency::~ChatLatency() {
  const QSignalBlocker blockSignals(this);
  finish("canceled");
}

QString ChatLatency::replyId() const { return replyId_; }

QString ChatLatency::start(Kind kind, const QString& chatId, QQuickItem* feed) {
  if (!reporting_ && !chatLatencyLog().isDebugEnabled()) {
    return {};
  }
  const auto accepted = Clock::now();
  finish("superseded");

  kind_ = kind;
  stage_ = Stage::Started;
  chatId_ = chatId;
  feed_ = feed;
  started_ = accepted;
  saveStart_ = saveEnd_ = generationStart_ = generationEnd_ = {};
  auto* window = feed ? feed->window() : nullptr;
  if (!windowVisible(window) || !feed->isVisible()) {
    finish("not_visible");
    return {};
  }
  if (reporting_) {
    token_ = QUuid::createUuid().toString(QUuid::Id128);
  }
  windowVisibility_ = connect(
      window, &QWindow::visibilityChanged, this,
      [this](QWindow::Visibility visibility) {
        if (visibility == QWindow::Hidden || visibility == QWindow::Minimized) {
          notVisible();
        }
      });
  deadline_.start(attemptLimit);
  return token_;
}

bool ChatLatency::at(Stage stage, const QString& chatId) const {
  return stage_ == stage && chatId_ == chatId;
}

void ChatLatency::saveStarted(const QString& chatId) {
  if (at(Stage::Started, chatId) && kind_ == Send) {
    saveStart_ = Clock::now();
    stage_ = Stage::Saving;
  }
}

void ChatLatency::saveFinished(const QString& chatId) {
  if (at(Stage::Saving, chatId)) {
    saveEnd_ = Clock::now();
    stage_ = Stage::Saved;
  }
}

void ChatLatency::generationStarted(const QString& chatId) {
  if (at(Stage::Saved, chatId) ||
      (at(Stage::Started, chatId) && kind_ == Retry)) {
    generationStart_ = Clock::now();
    stage_ = Stage::Generating;
  }
}

void ChatLatency::generationFinished(const QString& chatId) {
  if (at(Stage::Generating, chatId)) {
    generationEnd_ = Clock::now();
    stage_ = Stage::Generated;
  }
}

void ChatLatency::replyApplied(const QString& chatId, const QString& replyId) {
  if (!at(Stage::Generated, chatId)) {
    return;
  }
  auto* window = feed_ ? feed_->window() : nullptr;
  if (!windowVisible(window) || !feed_->isVisible() || replyId.isEmpty()) {
    finish("not_visible");
    return;
  }

  stage_ = Stage::Frame;
  auto frame = std::make_shared<FrameWatch>();
  frame->feed = feed_;
  frame_ = frame;

  // During synchronization Qt blocks the GUI thread, so the item geometry and
  // pointers can be inspected. At submission only the render-side flag and the
  // atomic result are used.
  synchronize_ = connect(
      window, &QQuickWindow::afterSynchronizing, window,
      [frame, window] {
        frame->synchronized = false;
        if (frame->submission.load() != 0 || !windowVisible(window) ||
            !frame->feed || !frame->feed->isVisible() ||
            !hasVisibleBody(frame->body.data())) {
          return;
        }
        auto* body = frame->body.data();
        auto* feed = frame->feed.data();
        const auto visibleBody =
            body->mapRectToScene(body->boundingRect())
                .intersected(feed->mapRectToScene(feed->boundingRect()));
        frame->synchronized =
            visibleBody.intersects(QRectF(QPointF(), QSizeF(window->size())));
      },
      Qt::DirectConnection);
  submit_ = connect(
      window, &QQuickWindow::afterFrameEnd, window,
      [frame, started = started_] {
        if (!frame->synchronized) {
          return;
        }
        frame->synchronized = false;
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() -
                                                                 started)
                .count();
        qint64 pending = 0;
        frame->submission.compare_exchange_strong(pending, elapsed + 1);
      },
      Qt::DirectConnection);
  report_ = connect(
      window, &QQuickWindow::afterFrameEnd, this,
      [this, frame] {
        if (frame_ == frame && frame->submission.load() > 0) {
          finish("visible");
        }
      },
      Qt::QueuedConnection);

  deadline_.start(frameLimit);
  replyId_ = replyId;
  emit replyIdChanged();
}

void ChatLatency::observeReply(QQuickItem* body, bool matches) {
  if (!frame_) {
    return;
  }
  if (matches) {
    frame_->body = body;
  } else if (frame_->body == body) {
    frame_->body.clear();
  }
}

void ChatLatency::failed(const QString& chatId) {
  if (at(Stage::Saving, chatId)) {
    finish("save_failed");
  } else if (at(Stage::Generating, chatId)) {
    finish("generation_failed");
  }
}

void ChatLatency::disconnected() { finish("disconnected"); }

void ChatLatency::notVisible() { finish("not_visible"); }

void ChatLatency::historyReset() {
  if (stage_ == Stage::Frame) {
    finish("not_visible");
  }
}

void ChatLatency::finish(const char* outcome) {
  if (stage_ == Stage::Idle) {
    return;
  }

  const auto submitted = frame_ ? frame_->submission.exchange(-1) : 0;
  const char* attempt = kind_ == Send ? "send" : "retry";
  QVariantMap report;
  if (!token_.isEmpty()) {
    report.insert("token", token_);
  }
  if (submitted > 0) {
    const auto elapsed = std::chrono::nanoseconds(submitted - 1);
    const auto frameTime =
        started_ + std::chrono::duration_cast<Clock::duration>(elapsed);
    const auto totalMs = milliseconds(elapsed);
    const auto saveMs = milliseconds(saveEnd_ - saveStart_);
    const auto generationMs = milliseconds(generationEnd_ - generationStart_);
    const auto frameMs = milliseconds(frameTime - generationEnd_);
    const auto save =
        kind_ == Send ? QString::number(saveMs) : QStringLiteral("n/a");
    qCDebug(chatLatencyLog).nospace().noquote()
        << "attempt=" << attempt << " outcome=visible"
        << " total_ms=" << totalMs << " save_rpc_ms=" << save
        << " generation_rpc_ms=" << generationMs << " ui_frame_ms=" << frameMs;
    if (!report.isEmpty()) {
      report.insert("outcome", QStringLiteral("visible"));
      report.insert("elapsed_ms", totalMs);
      report.insert("generation_rpc_ms", generationMs);
      report.insert("ui_frame_ms", frameMs);
      if (kind_ == Send) {
        report.insert("save_rpc_ms", saveMs);
      }
    }
  } else {
    const auto elapsed = milliseconds(Clock::now() - started_);
    qCDebug(chatLatencyLog).nospace()
        << "attempt=" << attempt << " outcome=" << outcome
        << " elapsed_ms=" << elapsed;
    if (!report.isEmpty()) {
      report.insert("outcome", QString::fromLatin1(outcome));
      report.insert("elapsed_ms", elapsed);
    }
  }

  deadline_.stop();
  disconnect(windowVisibility_);
  disconnect(synchronize_);
  disconnect(submit_);
  disconnect(report_);
  frame_.reset();
  feed_.clear();
  chatId_.clear();
  token_.clear();
  stage_ = Stage::Idle;
  if (!replyId_.isEmpty()) {
    replyId_.clear();
    emit replyIdChanged();
  }
  if (!report.isEmpty()) {
    emit reportReady(report);
  }
}

}  // namespace jay
