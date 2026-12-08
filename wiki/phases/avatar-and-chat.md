# Avatar and chat pages

The window provides two tabs. Presence displays the portrait from the Stitch desktop design. Chat loads open conversations after registration and remembers the selected chat ID while the list remains valid. The list follows the daemon's access rules and default page size. Refresh repeats the list request; a disconnect hides the list and history until reconnection.

The connection model relays chat commands and results through queued Qt signals. Socket I/O, decoding, and deadlines stay on the IPC worker.

Qt Quick development dependencies are required for the desktop build.

## Presence visual direction

The Presence tab adapts the Jay App desktop mockup. The desktop layout splits the portrait stage and session context in a 7:5 ratio. Narrow windows stack the panels in a scroll view. Portrait and Close-up change the framing locally. The status and retry action reflect the actual daemon session. An optional, decorative idle portrait motion is available, with a pause control. It does not represent agent activity or avatar expressions.

Navigation accepts input immediately and reveals the destination over 145 ms.
Primary controls share hover, press, focus and selection feedback. Refresh keeps
the previous list visible during loading and on error. A successful response
reconciles selection by chat ID.

Chat uses the header connection status on wide windows and an inline status at
640 logical pixels and below. Retry appears only while offline. Loading and failure messages distinguish fetching the list, reading history, saving the message, and generating the reply.

## Conversation history and sending

The chat page retrieves history using RPC 303. It follows the forward sequence cursor in pages of 30 and checks that message IDs belong to the selected conversation. Rendering uses plain text. A Chat selection can change during an IPC operation; a reply for a previous selection cannot populate the new selection. Navigating away from a tab and reconnecting leave drafts in the running app.

Sending first persists the user's message with RPC 300 and then requests a reply with RPC 350. The draft only clears after the first acknowledgement. A failed reply offers a reply-only retry, not a second write of the user message. If delivery was not confirmed, the UI keeps the draft and asks the user to review history before resuming it. Drafts are in memory, not persisted across app restarts. The generation timeout is longer than the normal IPC timeout.

New opens a local title dialog and creates a conversation via RPC 200. The composer limits requests to 4,000 characters. Streamed replies and the animated character are outside this change.

To repeat the narrow-window chat check, run `bash tests/test_chat_socket.sh /path/to/jayd`. The fixture uses Qt Test, an isolated runtime directory and SQLite database, and a mock provider. It opens no user data and does not stop the running Jay session.
