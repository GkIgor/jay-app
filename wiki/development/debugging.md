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

## Trace chat latency

Start the app in the same desktop session as Jay Core:

```sh
make prepare
QT_LOGGING_RULES='jay.chat.latency.debug=true' ./build-debug/jay-app
```

The diagnostic category is off by default. It logs to the Qt diagnostic stream,
typically stderr. A daemon that advertises chat latency support also receives
a completed measurement over the existing socket, even with console logging
off. The daemon stores it alongside its own timings in the private SQLite
journal. Older daemons support console tracing as before. Send with the button or keyboard activation of the focused button. The
monotonic clock starts when Chat accepts the action, before dispatching IPC.
These samples are from the isolated X11 test.

```text
jay.chat.latency: attempt=send outcome=visible total_ms=637 save_rpc_ms=194 generation_rpc_ms=429 ui_frame_ms=12
jay.chat.latency: attempt=retry outcome=visible total_ms=443 save_rpc_ms=n/a generation_rpc_ms=429 ui_frame_ms=13
jay.chat.latency: attempt=send outcome=disconnected elapsed_ms=610
```

| Field | Measurement |
| --- | --- |
| `total_ms` | Accepted action through the first qualifying Qt frame submission |
| `save_rpc_ms` | From dispatch of the save request in the UI through its acknowledged result on the UI thread |
| `generation_rpc_ms` | From dispatch of generation through the matching persisted reply result on the UI thread. Includes IPC, provider latency, Core work, and reply persistence |
| `ui_frame_ms` | From the matching reply result reaching the UI through Qt frame submission |

Each duration is rounded down to whole milliseconds. Small gaps between
dispatches are included in the total. Retry starts a new attempt and only
requests generation, so the save bucket is `n/a`.

The chat tracks the reply's delegate after synchronization and records
`QQuickWindow::afterFrameEnd` for the same frame when the reply body intersects
the feed viewport in an exposed window. This measures submission by Qt. The
compositor, monitor scanout, and physical presentation are outside the
measurement. [Qt Quick window lifecycle](https://doc.qt.io/qt-6/qquickwindow.html#afterFrameEnd)

Changing chats, leaving Chat, hiding the window, or removing the pending reply
before submission ends the attempt as `not_visible`. Transport loss and rejected
requests have distinct outcomes. A reply without a qualifying frame expires
after two seconds. Other active attempts expire within 60 seconds, and a new
action can supersede an unfinished trace. A non-visible outcome reports elapsed
time without a success total. The trace omits message contents, chat and request
IDs, history, and authentication information.

### Compare runs

Use the same Jay revisions, build type, Qt platform and renderer, window size,
display configuration, mock or provider/model, network conditions, and starting
chat history. Let a warm-up run finish, then repeat the same input in equivalent
chats with Chat visible and selected. Compare the median and p95 for each
bucket, keeping visible sends, retries, and failures distinct. Keep X11 and
offscreen samples distinct. The generation bucket cannot isolate provider time.

For an isolated reproduction with no live provider requests, build Jay Core and
run the chat socket test. The test injects 180 ms into the save round trip and
420 ms into generation, then checks those buckets and the trace outcomes.

```sh
env -u DISPLAY JAY_TEST_CHAT_LATENCY=1 bash tests/test_chat_socket.sh /path/to/jayd
```

On a desktop with X11 available, preserve `DISPLAY` to exercise the native
`xcb` window. The test prints its output directory. Read `result.log` there
for the trace samples.

To assert that the daemon keeps the matching rows across restart, enable the
store check with a daemon built with journal support:

```sh
env -u DISPLAY JAY_TEST_CHAT_LATENCY=1 JAY_TEST_CHAT_LATENCY_STORE=1 \
  bash tests/test_chat_socket.sh /path/to/jayd
```
