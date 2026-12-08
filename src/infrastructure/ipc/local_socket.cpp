#include "local_socket.h"

#include <QDir>
#include <QLoggingCategory>

namespace jay::ipc {

Q_LOGGING_CATEGORY(ipcLog, "jay.ipc", QtWarningMsg)

bool LocalSocket::openDaemon() {
  if (state() != UnconnectedState) {
    return false;
  }

  const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
  if (!QDir::isAbsolutePath(runtime)) {
    qCWarning(ipcLog) << "XDG_RUNTIME_DIR must contain an absolute path.";
    return false;
  }

  qCDebug(ipcLog) << "Opening daemon UNIX socket.";
  connectToServer(QDir(runtime).filePath(QStringLiteral("jay/jay.sock")));
  return true;
}

}  // namespace jay::ipc
