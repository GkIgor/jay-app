# Build instructions

Use CMake 3.21+, a C++20 compiler, and Qt 6.4+ with Quick, Quick Controls 2, and Network. Install the corresponding Qt Quick, Quick Controls, and Layouts QML runtime modules if your distribution packages them separately.

From the repository root, use `make prepare` to configure and build with the
Debug preset. Use `make run` to build and launch the app.

Start the daemon in the same desktop session to use its socket.

On Ubuntu 24.04, install the desktop dependencies with:

```sh
sudo apt install build-essential cmake qt6-base-dev qt6-declarative-dev \
  qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts \
  qml6-module-qtquick-templates qml6-module-qtquick-window qml6-module-qtqml \
  qml6-module-qtqml-workerscript
```
