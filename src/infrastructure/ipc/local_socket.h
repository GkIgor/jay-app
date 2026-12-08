#pragma once

#include <QLocalSocket>

namespace jay::ipc {

class LocalSocket final : public QLocalSocket {
 public:
  bool openDaemon();
};

}  // namespace jay::ipc
