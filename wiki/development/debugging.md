# Debugging

Install the [build dependencies](build-instructions.md), Make, and either GDB or LLDB. Run these commands from the repository root:

```sh
cmake --preset debug
cmake --build --preset debug
```

Launch the executable with either debugger:

```sh
gdb --args ./build-debug/jay-app
lldb -- ./build-debug/jay-app
```

In GDB, run `break jay::ConnectionModel::reconnect`. In LLDB, run
`breakpoint set --name jay::ConnectionModel::reconnect`. Type `run` in either
debugger. Launch from the same desktop session as the daemon so the process
inherits its `XDG_RUNTIME_DIR`.

## Trace the daemon connection

```sh
QT_LOGGING_RULES='jay.ipc.debug=true;jay.connection.debug=true;jay.session.debug=true' \
QT_MESSAGE_PATTERN='[%{time process}] %{type} %{category}: %{message}' \
  ./build-debug/jay-app
```

The trace shows socket connection attempts, registration request IDs, and presentation state transitions.
Warnings are enabled by default. The debug messages omit socket paths and
payloads. Future operations should log request IDs, operation names, elapsed times, and outcome codes at the session boundary.
