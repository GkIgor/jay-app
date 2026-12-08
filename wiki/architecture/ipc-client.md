# Core boundary

The IPC worker opens `$XDG_RUNTIME_DIR/jay/jay.sock` asynchronously. Once the socket connects, the session sends the protocol v1 registration request (type 100) as `client_jay_app`. The daemon writes one JSON response per line. The session accepts registration only after a response with the matching request ID, protocol version, operation type, and success status.

The worker owns the socket and deadline timer on a dedicated QThread. The UI sends connection requests and receives state changes through queued Qt signals. At shutdown, the model stops and joins the worker thread.

The setup deadline covers both socket connection and registration. A disconnect, rejection, oversized frame, invalid JSON, or timeout ends the session and enables manual retry. The presentation model maps the session signals to UI states. Diagnostics omit payloads.

After registration, the chat page uses RPC 204 to fetch active conversations visible to the registered client, including shared conversations when permitted. Requests are serialized on the IPC worker. A rejected request leaves the registered session available for a refresh. A timeout closes the connection so the client does not race a request whose outcome is unknown.

Chat creation uses type 200. The feed pages through type 303 by sequence number. Sending uses type 300 to save a user message and type 350 to generate a reply. The worker correlates requests by ID, verifies message chat IDs, and applies a 45-second deadline to generation. A failed or lost acknowledgement never automatically replays a write. The chat view briefly queues list or history intent when the session is busy and keeps drafts isolated by chat ID.
