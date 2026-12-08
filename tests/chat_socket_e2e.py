import json, os, pathlib, socket, socketserver, subprocess, sys, tempfile, threading, time, uuid

binary=pathlib.Path(sys.argv[1]).resolve()
app=pathlib.Path(sys.argv[2]).resolve()
output=pathlib.Path(sys.argv[3]).resolve()


class ReplyFailureProxy(socketserver.ThreadingUnixStreamServer):
    daemon_threads = True

    def __init__(self, listen, upstream):
        self.upstream = upstream
        self.clients = set()
        self.guard = threading.Lock()
        self.fail_next_reply = True
        super().__init__(listen, SocketForwarder)

    def disconnect_clients(self):
        with self.guard:
            for client in self.clients:
                try:
                    client.shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass


class SocketForwarder(socketserver.StreamRequestHandler):
    # Relay all real RPCs except one deliberately rejected ProcessChat.
    def handle(self):
        with self.server.guard:
            self.server.clients.add(self.request)
        try:
            with socket.socket(socket.AF_UNIX) as backend:
                backend.settimeout(8)
                backend.connect(str(self.server.upstream))
                with backend.makefile("rb") as replies:
                    for frame in self.rfile:
                        request = json.loads(frame)
                        with self.server.guard:
                            reject = request["type"] == 350 and self.server.fail_next_reply
                            if reject:
                                self.server.fail_next_reply = False
                        if reject:
                            response = {
                                "protocol_version": request["protocol_version"],
                                "request_id": request["request_id"],
                                "type": request["type"],
                                "status": 9,
                            }
                            self.wfile.write(json.dumps(response).encode() + b"\n")
                        else:
                            if request["type"] == 350:
                                time.sleep(0.18)  # Allow the view to select another chat.
                            backend.sendall(frame)
                            response = replies.readline()
                            if not response:
                                return
                            self.wfile.write(response)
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
                rpc(100,{'client_id':'client_jay_app'})
                a=rpc(200,{'title':'Audit A'})['chat']['id']
                b=rpc(200,{'title':'Audit B'})['chat']['id']
                for n in range(1,33): rpc(300,{'chat_id':a,'content':f'Synthetic A {n}'})
                rpc(300,{'chat_id':b,'content':'Synthetic B only'})
            front = home / 'front'
            (front / 'jay').mkdir(parents=True, mode=0o700)
            front.chmod(0o700)
            proxy = ReplyFailureProxy(str(front / 'jay' / 'jay.sock'), path)
            threading.Thread(target=proxy.serve_forever, daemon=True).start()
            ready=home/'ready'
            restart=home/'restart'
            display=os.getenv('DISPLAY')
            graphics=dict(env, QT_QPA_PLATFORM='xcb' if display else 'offscreen',QT_SCALE_FACTOR_ROUNDING_POLICY='Round',QT_FONT_DPI='96')
            graphics['XDG_RUNTIME_DIR'] = str(front)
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
                time.sleep(.5)
                daemon=start()
                ready.touch()
                code=gui.wait(timeout=20)
                assert code==0,(code,(output/'result.log').read_text())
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
