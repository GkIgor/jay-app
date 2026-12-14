#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>
#include <functional>

#include "connection_model.h"

QQuickItem* find(QQuickItem* item, const QString& key, bool name = false) {
  if (item->isVisible() &&
      (name ? item->objectName() : item->property("text").toString()) == key)
    return item;
  for (auto* child : item->childItems())
    if (auto* answer = find(child, key, name)) return answer;
  return nullptr;
}

bool waitFor(const std::function<bool()>& test) {
  for (int i = 0; i < 250; ++i) {
    if (test()) return true;
    QTest::qWait(20);
  }
  return false;
}

#define CHECK(x)                    \
  do {                              \
    if (!(x)) {                     \
      qCritical() << "FAIL:" << #x; \
      return 1;                     \
    }                               \
  } while (0)

int main(int argc, char** argv) {
  QGuiApplication app(argc, argv);
  QQuickStyle::setStyle("Basic");
  jay::ConnectionModel m;
  QQmlApplicationEngine engine;
  engine.setInitialProperties({{"connection", QVariant::fromValue(&m)}});
  engine.load(QUrl("qrc:/qt/qml/Jay/App/Main.qml"));
  CHECK(!engine.rootObjects().isEmpty());
  auto* win = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
  CHECK(win != nullptr);
  QTest::qWait(120);
  win->resize(360, 620);
  QTest::qWait(180);
  auto named = [&](QString s) { return find(win->contentItem(), s, true); };
  auto text = [&](QString s) { return find(win->contentItem(), s); };
  auto click = [&](QQuickItem* item) {
    if (!item) return false;
    QTest::mouseClick(
        win, Qt::LeftButton, {},
        item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
    return true;
  };
  auto count = [&] {
    auto* feed = named("messageFeed");
    return feed ? feed->property("count").toInt() : -1;
  };
  auto draft = [&] {
    auto* editor = named("chatComposer");
    return editor ? editor->property("text").toString() : QString();
  };
  auto typeKey = [&](Qt::Key key) {
    if (!click(named("chatComposer"))) return false;
    QTest::keyClick(win, key);
    QTest::qWait(25);
    return true;
  };

  auto* ambient = win->findChild<QObject*>("avatarAmbient");
  CHECK(ambient && waitFor([&] {
          return ambient->property("xScale").toDouble() > 1.001;
        }));
  CHECK(click(text("Pause motion")));
  CHECK(waitFor([&] {
    return text("Play motion") && ambient->property("xScale").toDouble() == 1;
  }));
  CHECK(click(text("Chat")));
  m.reconnect();
  CHECK(waitFor([&] { return text("Audit A") && text("Audit B"); }));
  CHECK(win->width() == 360);
  CHECK(click(text("Audit A")));
  CHECK(waitFor([&] { return count() == 32 && text("Synthetic A 32"); }));
  CHECK(typeKey(Qt::Key_X));
  CHECK(draft() == "x");
  CHECK(click(text("Audit B")));
  CHECK(waitFor([&] { return count() == 1 && text("Synthetic B only"); }));
  CHECK(draft().isEmpty());
  CHECK(typeKey(Qt::Key_B));
  CHECK(draft() == "b");
  CHECK(click(text("Audit A")));
  CHECK(waitFor([&] { return count() == 32 && draft() == "x"; }));
  CHECK(click(named("sendMessage")));
  CHECK(waitFor([&] {
    return count() == 33 && named("retryReply") &&
           named("retryReply")->property("enabled").toBool() &&
           draft().isEmpty();
  }));
  QSignalSpy replies(&m, &jay::ConnectionModel::chatProcessed);
  CHECK(click(named("retryReply")));
  CHECK(click(text("Audit B")));
  CHECK(replies.count() == 1 || replies.wait(5000));
  CHECK(waitFor([&] { return count() == 1 && draft() == "b"; }));
  CHECK(!text("Mock Response"));
  QFile restart(argv[1]);
  CHECK(restart.open(QIODevice::WriteOnly));
  restart.close();
  CHECK(
      waitFor([&] { return m.state() == jay::ConnectionModel::Unavailable; }));
  CHECK(draft() == "b");
  CHECK(waitFor([&] { return QFile::exists(argv[2]); }));
  m.reconnect();
  CHECK(waitFor([&] { return count() == 1 && draft() == "b"; }));
  CHECK(click(text("Audit A")));
  CHECK(waitFor([&] {
    return count() == 34 && text("Mock Response") && draft().isEmpty();
  }));
  CHECK(win->grabWindow().save(argv[3]));
  CHECK(click(named("newChat")));
  auto* dlg = win->findChild<QObject*>("newChatDialog");
  CHECK(dlg && waitFor([&] { return dlg->property("visible").toBool(); }));
  auto* title = dlg->findChild<QQuickItem*>("newChatTitle");
  CHECK(title && title->setProperty("text", "Audit New"));
  QTest::keyClick(win, Qt::Key_Return);
  CHECK(waitFor([&] {
    return text("Audit New") && count() == 0 && text("No messages yet.");
  }));
  CHECK(typeKey(Qt::Key_N));
  CHECK(draft() == "n");
  CHECK(click(named("sendMessage")));
  CHECK(waitFor([&] { return count() == 2 && text("Mock Response"); }));
  if (qEnvironmentVariableIsSet("JAY_TEST_CHAT_LATENCY_STORE")) {
    const auto marker = QFileInfo(argv[1]).dir().filePath("visible-report");
    CHECK(waitFor([&] { return QFile::exists(marker); }));
  }
  if (qEnvironmentVariableIsSet("JAY_TEST_CHAT_LATENCY")) {
    CHECK(typeKey(Qt::Key_K));
    auto* send = named("sendMessage");
    CHECK(send && send->isEnabled());
    send->forceActiveFocus();
    QTest::keyClick(win, Qt::Key_Space);
    CHECK(waitFor([&] { return count() == 4 && draft().isEmpty(); }));

    CHECK(typeKey(Qt::Key_F));
    CHECK(click(named("sendMessage")));
    CHECK(waitFor([&] {
      return count() == 5 && named("retryReply") &&
             named("retryReply")->isEnabled();
    }));
    CHECK(click(named("retryReply")));
    CHECK(waitFor([&] { return count() == 6; }));

    CHECK(typeKey(Qt::Key_H));
    CHECK(click(named("sendMessage")));
    CHECK(waitFor([&] { return text("Jay is replying…") != nullptr; }));
    const auto replyCount = replies.count();
    win->hide();
    CHECK(waitFor([&] { return replies.count() == replyCount + 1; }));
    win->show();
    CHECK(waitFor([&] { return win->isExposed() && count() == 8; }));

    CHECK(typeKey(Qt::Key_V));
    CHECK(click(named("sendMessage")));
    CHECK(waitFor([&] { return text("Jay is replying…") != nullptr; }));
    auto* feed = named("messageFeed");
    CHECK(feed != nullptr);
    feed->setOpacity(0);
    CHECK(waitFor([&] { return count() == 10; }));
    QTest::qWait(2200);
    feed->setOpacity(1);
    CHECK(waitFor([&] { return text("Mock Response") != nullptr; }));

    CHECK(typeKey(Qt::Key_D));
    CHECK(click(named("sendMessage")));
    CHECK(waitFor(
        [&] { return m.state() == jay::ConnectionModel::Unavailable; }));
    CHECK(!text("Jay is replying…"));
    QTest::qWait(150);
  }
  qInfo() << "PASS: 32-message pagination, separate drafts, failed response + "
             "reply-only retry over real "
             "IPC, switch during reply without stale messages, draft across "
             "disconnect, history across "
             "daemon restart, new chat + send, and portrait motion pause at "
             "360 px.";
}
