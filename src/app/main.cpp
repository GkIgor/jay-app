#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <cstdlib>

#include "../features/connection/connection_model.h"

int main(int argc, char* argv[]) {
  QGuiApplication app(argc, argv);
  QCoreApplication::setApplicationName(QStringLiteral("Jay"));

  jay::ConnectionModel connection;
  QQuickStyle::setStyle(QStringLiteral("Basic"));
  QQmlApplicationEngine engine;
  engine.setInitialProperties(
      {{QStringLiteral("connection"), QVariant::fromValue(&connection)}});
  engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Jay/App/Main.qml")));
  if (engine.rootObjects().isEmpty()) {
    return EXIT_FAILURE;
  }

  connection.reconnect();
  return app.exec();
}
