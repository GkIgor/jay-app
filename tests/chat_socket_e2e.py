import json, os, pathlib, socket, socketserver, sqlite3, subprocess, sys, tempfile, threading, time, uuid
from collections import Counter

binary=pathlib.Path(sys.argv[1]).resolve()
app=pathlib.Path(sys.argv[2]).resolve()
output=pathlib.Path(sys.argv[3]).resolve()
trace_latency = os.getenv("JAY_TEST_CHAT_LATENCY") == "1"
save_delay = 0.18
generation_delay = 0.42
verify_store = os.getenv("JAY_TEST_CHAT_LATENCY_STORE") == "1"


def verify_latency(log):
    prefix = "jay.chat.latency: "
    rows = [
        dict(field.split("=", 1) for field in line.removeprefix(prefix).split())
        for line in log.splitlines() if line.startswith(prefix)
    ]
    assert Counter((row["attempt"], row["outcome"]) for row in rows) == {
        ("send", "visible"): 2,
        ("retry", "visible"): 1,
        ("retry", "not_visible"): 1,
        ("send", "not_visible"): 1,
        ("send", "generation_failed"): 2,
        ("send", "disconnected"): 1,
        ("send", "no_frame"): 1,
    }, rows
    for row in rows:
        if row["outcome"] != "visible":
            assert set(row) == {"attempt", "outcome", "elapsed_ms"}, row
            continue
        assert set(row) == {
            "attempt", "outcome", "total_ms", "save_rpc_ms",
            "generation_rpc_ms", "ui_frame_ms",
        }, row
        saving = row["save_rpc_ms"]
        assert int(row["generation_rpc_ms"]) >= int(generation_delay * 1000) - 1, row
        assert int(row["ui_frame_ms"]) >= 0, row
        if row["attempt"] == "retry":
            assert saving == "n/a", row
            save_ms = 0
        else:
            save_ms = int(saving)
            assert save_ms >= int(save_delay * 1000) - 1, row
        assert int(row["total_ms"]) >= (
            save_ms + int(row["generation_rpc_ms"]) + int(row["ui_frame_ms"])
        ), row
    print("PASS: latency buckets follow injected delays; one submission per visible attempt.")


def persisted_rows(home):
    database = home / "logs/chat-latency.sqlite3"
    assert database.stat().st_mode & 0o777 == 0o600
    assert database.parent.stat().st_mode & 0o777 == 0o700
    with sqlite3.connect(f"{database.as_uri()}?mode=ro", uri=True) as conn:
        conn.row_factory = sqlite3.Row
        return conn.execute("SELECT * FROM chat_latency ORDER BY id").fetchall()


def verify_persistence(home, before_ids, transport, private_values):
    rows = persisted_rows(home)
    assert before_ids <= {row["record_key"] for row in rows}
    tagged = [row for row in rows if row["kind"] in ("send", "retry")]
    expected = Counter({
        ("send", "visible"): 1,
        ("retry", "not_visible"): 1,
        ("send", "generation_failed"): 1,
    })
    if trace_latency:
        expected.update({
            ("send", "visible"): 1,
            ("retry", "visible"): 1,
            ("send", "not_visible"): 1,
            ("send", "no_frame"): 1,
            ("send", "generation_failed"): 1,
            ("send", None): 1,
        })
    actual = Counter((row["kind"], row["qt_outcome"]) for row in tagged)
    assert actual == expected, actual
    assert any(row["kind"] == "save" and row["qt_outcome"] is None for row in rows)
    for row in rows:
        assert set(row.keys()) == {
            "id", "record_key", "updated_at", "kind", "save_status",
            "generation_status", "save_us", "generation_us", "reply_persist_us",
            "qt_outcome", "qt_elapsed_ms", "qt_total_ms", "qt_save_rpc_ms",
            "qt_generation_rpc_ms", "qt_ui_frame_ms",
        }
        if row["qt_outcome"] != "visible":
            assert row["qt_total_ms"] is None and row["qt_ui_frame_ms"] is None
            continue
        assert row["generation_status"] == "ok"
        assert 0 <= row["generation_us"] < row["qt_generation_rpc_ms"] * 1000
        assert row["reply_persist_us"] >= 0
        if trace_latency:
            assert row["qt_generation_rpc_ms"] >= int(generation_delay * 1000) - 1
        if row["kind"] == "retry":
            assert row["save_status"] is None and row["qt_save_rpc_ms"] is None
        else:
            assert row["save_status"] == "ok" and row["save_us"] >= 0
            if trace_latency:
                assert row["qt_save_rpc_ms"] >= int(save_delay * 1000) - 1
                assert row["save_us"] < row["qt_save_rpc_ms"] * 1000

    visible_count = expected[("send", "visible")] + expected[("retry", "visible")]
    assert transport.duplicate_statuses == [4009] * visible_count
    data = (home / "logs/chat-latency.sqlite3").read_bytes()
    values = [*private_values, *transport.trace_tokens, *transport.trace_request_ids]
    assert all(value.encode() not in data for value in values)
    daemon_log = (output / "daemon.log").read_text()
    assert all(value not in daemon_log for value in transport.trace_tokens | transport.trace_request_ids)
    print("PASS: Core/Qt timings persisted after restart, duplicates rejected, and trace identifiers omitted.")
    example = next(row for row in tagged if row["kind"] == "send" and row["qt_outcome"] == "visible")
    columns = ("save_us", "generation_us", "reply_persist_us", "qt_total_ms",
               "qt_save_rpc_ms", "qt_generation_rpc_ms", "qt_ui_frame_ms")
    print("Persisted example:", " ".join(f"{name}={example[name]}" for name in columns))


class ReplyFailureProxy(socketserver.ThreadingUnixStreamServer):
    daemon_threads = True

    def __init__(self, listen, upstream, report_marker):
        self.upstream = upstream
        self.report_marker = report_marker
        self.clients = set()
        self.guard = threading.Lock()
        self.fail_next_reply = True
        self.duplicate_statuses = []
        self.trace_tokens = set()
        self.trace_request_ids = set()
        super().__init__(listen, SocketForwarder)

    def disconnect_clients(self):
        with self.guard:
            for client in self.clients:
                try:
                    client.shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass


class SocketForwarder(socketserver.StreamRequestHandler):
    # Relay requests to the real daemon, with controlled failures and delays.
    def handle(self):
        with self.server.guard:
            self.server.clients.add(self.request)
        try:
            with socket.socket(socket.AF_UNIX) as backend:
                backend.settimeout(8)
                backend.connect(str(self.server.upstream))
                with backend.makefile("rb") as replies:
                    reject_generation = False
                    disconnect_generation = False
                    for frame in self.rfile:
                        request = json.loads(frame)
                        operation = request["type"]
                        if verify_store and (operation == 351 or "chat_latency" in request):
                            trace = request["payload"] if operation == 351 else request["chat_latency"]
                            with self.server.guard:
                                self.server.trace_tokens.add(trace["token"])
                                self.server.trace_request_ids.add(request["request_id"])
                        if trace_latency and operation == 300:
                            content = request["payload"]["content"]
                            reject_generation = content == "f"
                            disconnect_generation = content == "d"
                            time.sleep(save_delay)
                        if operation == 350 and trace_latency:
                            time.sleep(generation_delay)
                            if disconnect_generation:
                                return
                        with self.server.guard:
                            reject = operation == 350 and (self.server.fail_next_reply or reject_generation)
                            if reject:
                                self.server.fail_next_reply = False
                                reject_generation = False
                        if reject:
                            response = {
                                "protocol_version": request["protocol_version"],
                                "request_id": request["request_id"],
                                "type": request["type"],
                                "status": 9,
                            }
                            self.wfile.write(json.dumps(response).encode() + b"\n")
                        else:
                            if operation == 350 and not trace_latency:
                                time.sleep(0.18)  # Allow the view to select another chat.
                            backend.sendall(frame)
                            response = replies.readline()
                            if not response:
                                return
                            self.wfile.write(response)
                            if verify_store and operation == 351 and request["payload"]["outcome"] == "visible":
                                request["request_id"] = str(uuid.uuid4())
                                backend.sendall(json.dumps(request).encode() + b"\n")
                                duplicate = json.loads(replies.readline())
                                with self.server.guard:
                                    self.server.trace_request_ids.add(request["request_id"])
                                    self.server.duplicate_statuses.append(duplicate["status"])
                                if json.loads(response)["status"] == 0:
                                    self.server.report_marker.touch()
        except (ConnectionError, OSError):
            return
        finally:
            with self.server.guard:
                self.server.clients.discard(self.request)

with tempfile.TemporaryDirectory(prefix="jay-ui-db-") as temp:
    home=pathlib.Path(temp)
    env={'PATH':'/usr/bin:/bin','HOME':temp,'XDG_RUNTIME_DIR':temp,'XDG_CONFIG_HOME':str(home/'config'),'XDG_DATA_HOME':str(home/'data'),'XDG_CACHE_HOME':str(home/'cache'),'JAY_DB_PATH':str(home/'fixture.db'),'LLM_PROVIDER':'mock'}
    path=home/'jay/jay.sock'
    daemon=None
    gui=None
    proxy=None
    before_ids = set()
    with (output/'daemon.log').open('w') as log:
        def start():
            proc=subprocess.Popen([binary],cwd=home,env=env,stdout=log,stderr=log)
            for _ in range(200):
                if path.exists(): return proc
                assert proc.poll() is None
                time.sleep(.025)
            raise AssertionError('socket did not appear')
        try:
            daemon=start()
            with socket.socket(socket.AF_UNIX) as peer:
                peer.settimeout(5)
                peer.connect(str(path))
                reader=peer.makefile('rb')
                def rpc(code,payload):
                    req=dict(protocol_version=1,request_id=str(uuid.uuid4()),client_id='client_jay_app',type=code,payload=payload)
                    peer.sendall(json.dumps(req).encode()+b'\n')
                    resp=json.loads(reader.readline())
                    assert resp['status']==0 and resp['request_id']==req['request_id'],resp
                    return resp.get('payload',{})
                registration = rpc(100, {'client_id': 'client_jay_app'})
                if verify_store:
                    assert registration.get("chat_latency") is True
                a=rpc(200,{'title':'Audit A'})['chat']['id']
                b=rpc(200,{'title':'Audit B'})['chat']['id']
                for n in range(1,33): rpc(300,{'chat_id':a,'content':f'Synthetic A {n}'})
                rpc(300,{'chat_id':b,'content':'Synthetic B only'})
            front = home / 'front'
            (front / 'jay').mkdir(parents=True, mode=0o700)
            front.chmod(0o700)
            proxy = ReplyFailureProxy(str(front / 'jay' / 'jay.sock'), path, home / "visible-report")
            threading.Thread(target=proxy.serve_forever, daemon=True).start()
            ready=home/'ready'
            restart=home/'restart'
            display=os.getenv('DISPLAY')
            graphics=dict(env, QT_QPA_PLATFORM='xcb' if display else 'offscreen',QT_SCALE_FACTOR_ROUNDING_POLICY='Round',QT_FONT_DPI='96')
            graphics['XDG_RUNTIME_DIR'] = str(front)
            if verify_store:
                graphics["JAY_TEST_CHAT_LATENCY_STORE"] = "1"
            if trace_latency:
                graphics.update(
                    JAY_TEST_CHAT_LATENCY="1",
                    QT_LOGGING_RULES="jay.chat.latency.debug=true",
                    QT_MESSAGE_PATTERN="%{category}: %{message}",
                )
            if display:
                graphics['DISPLAY']=display
                graphics['XAUTHORITY']=os.environ.get('XAUTHORITY',str(pathlib.Path.home()/'.Xauthority'))
            else:
                graphics['QT_QUICK_BACKEND']='software'
            print('Qt platform:',graphics['QT_QPA_PLATFORM'],flush=True)
            with (output/'result.log').open('w') as result:
                gui=subprocess.Popen([app,restart,ready,output/'narrow.png'],cwd=home,env=graphics,stdout=result,stderr=result)
                for _ in range(400):
                    if restart.exists(): break
                    code=gui.poll()
                    if code is not None:
                        raise AssertionError((code,(output/'result.log').read_text()))
                    time.sleep(.025)
                else: raise AssertionError('GUI did not request restart')
                proxy.disconnect_clients()
                daemon.terminate()
                assert daemon.wait(timeout=5)==0
                if verify_store:
                    before = persisted_rows(home)
                    before_ids = {row["record_key"] for row in before}
                    assert any(row["qt_outcome"] == "not_visible" for row in before)
                time.sleep(.5)
                daemon=start()
                ready.touch()
                code=gui.wait(timeout=20)
                assert code==0,(code,(output/'result.log').read_text())
            if trace_latency:
                verify_latency((output/'result.log').read_text())
            if verify_store:
                daemon.terminate()
                assert daemon.wait(timeout=5) == 0
                daemon = start()
                verify_persistence(home, before_ids, proxy, [
                    a, b, "client_jay_app", "Synthetic A 32", "Synthetic B only",
                    "Mock Response", str(home),
                ])
        finally:
            if proxy:
                proxy.shutdown()
                proxy.server_close()
            if gui and gui.poll() is None:
                gui.terminate()
                gui.wait(timeout=5)
            if daemon and daemon.poll() is None:
                daemon.terminate()
                daemon.wait(timeout=5)
