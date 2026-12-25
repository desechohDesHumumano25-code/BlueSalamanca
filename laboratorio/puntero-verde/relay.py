"""Local, scoped PunteroVerde demo. No external traffic or OS input."""
import argparse, ctypes, hmac, http.client, json, os, pathlib, secrets, sys, threading, time, urllib.request, urllib.error
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = pathlib.Path(__file__).resolve().parent
PORT = 47653
ORIGIN = f"http://127.0.0.1:{PORT}"
SESSION = ROOT / ".session.json"
LOCK = threading.RLock()
STATE = {}
def init():
    STATE.clear()
    STATE.update(admin=secrets.token_urlsafe(32), pair=secrets.token_urlsafe(18), client=None,
                 seen=0.0, pending=None, results={}, seq=0)
def prune():
    now = time.monotonic()
    p = STATE["pending"]
    if p and (now-p["created"]>10 or now-STATE["seen"]>5):
        STATE["results"][p["id"]]={"state":"expired", "id":p["id"]}
        STATE["pending"]=None
    if now-STATE["seen"]>5: STATE["client"]=None
    while len(STATE["results"])>32: STATE["results"].pop(next(iter(STATE["results"])))
def same(a,b):
    try: return isinstance(a,str) and hmac.compare_digest(a,b)
    except TypeError: return False
class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def out(self,status,data,content_type="application/json; charset=utf-8"):
        if not isinstance(data,bytes): data=json.dumps(data).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type",content_type)
        self.send_header("Content-Length",str(len(data)))
        self.send_header("Cache-Control","no-store")
        self.send_header("X-Content-Type-Options","nosniff")
        self.send_header("X-Frame-Options","DENY")
        self.send_header("Referrer-Policy","no-referrer")
        self.send_header("Content-Security-Policy","default-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'self' 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'")
        self.end_headers(); self.wfile.write(data)
    def host(self):
        return self.headers.get("Host")==ORIGIN.split("://",1)[1] and self.headers.get("Origin") in (None,ORIGIN)
    def do_GET(self):
        if not self.host(): return self.out(403,{"error":"host/origin"})
        if self.path=="/prueba.html": return self.out(200,(ROOT/"prueba.html").read_bytes(),"text/html; charset=utf-8")
        if self.path=="/otra.html": return self.out(200,b"<title>Otra pestana</title><h1>Esta pestana no tiene puntero.</h1>","text/html; charset=utf-8")
        return self.out(404,{"error":"path"})
    def do_POST(self):
        if not self.host(): return self.out(403,{"error":"host/origin"})
        page_paths={"/api/connect","/api/poll","/api/ack","/api/disconnect"}
        admin_paths={"/api/send","/api/status"}
        if self.path not in page_paths|admin_paths: return self.out(404,{"error":"path"})
        if self.path in admin_paths and self.headers.get("Origin") is not None: return self.out(403,{"error":"admin origin"})
        token=STATE["pair"] if self.path in page_paths else STATE["admin"]
        if not same(self.headers.get("Authorization"),"Bearer "+token): return self.out(401,{"error":"auth"})
        try:
            length=int(self.headers.get("Content-Length","0"))
            if not 0<length<=4096 or self.headers.get("Content-Type","").split(";")[0]!="application/json": raise ValueError()
            data=json.loads(self.rfile.read(length))
            if not isinstance(data,dict): raise ValueError()
        except Exception: return self.out(400,{"error":"body"})
        with LOCK:
            prune()
            if self.path in page_paths:
                client=data.get("client")
                if not isinstance(client,str) or not 8<=len(client)<=80: return self.out(400,{"error":"client"})
                if self.path=="/api/connect":
                    if STATE["client"] not in (None,client): return self.out(409,{"error":"another tab already connected"})
                    STATE["client"]=client;STATE["seen"]=time.monotonic()
                    return self.out(200,{"ok":True})
                if STATE["client"]!=client: return self.out(409,{"error":"not connected"})
                STATE["seen"]=time.monotonic()
                if self.path=="/api/disconnect":
                    STATE["seen"]=0;prune()
                    return self.out(200,{"ok":True})
                if self.path=="/api/poll":
                    p=STATE["pending"]
                    return self.out(200,{"command":{"id":p["id"],"action":p["action"],"expires":p["expires"]} if p and p["client"]==client else None})
                p=STATE["pending"]; i=data.get("id")
                if p and i==p["id"] and p["client"]==client and data.get("state") in ("done","rejected"):
                    allowed={"id","state","physical","green","focusStable","documentFocusedBefore","documentFocusedAfter","error"}
                    STATE["results"][i]={k:v for k,v in data.items() if k in allowed};STATE["pending"]=None
                    return self.out(200,{"ok":True})
                if isinstance(i,int) and i in STATE["results"]: return self.out(200,{"ok":True})
                return self.out(409,{"error":"stale command"})
            if self.path=="/api/status":
                i=data.get("id")
                if i is None: return self.out(200,{"connected":STATE["client"] is not None,"busy":STATE["pending"] is not None})
                if not isinstance(i,int): return self.out(400,{"error":"id"})
                if i in STATE["results"]: return self.out(200,STATE["results"][i])
                return self.out(200,{"state":"pending" if STATE["pending"] and STATE["pending"]["id"]==i else "unknown","id":i})
            if set(data)!={"action"} or data["action"] not in ("move","click"): return self.out(400,{"error":"only move or click"})
            if not STATE["client"]: return self.out(409,{"error":"no test tab connected"})
            if STATE["pending"]: return self.out(409,{"error":"command pending"})
            STATE["seq"]+=1
            STATE["pending"]={"id":STATE["seq"],"action":data["action"],"client":STATE["client"],"created":time.monotonic(),"expires":int((time.time()+10)*1000)}
            return self.out(202,{"id":STATE["seq"]})
def request(path, token,data,origin=None,base=ORIGIN):
    headers={"Authorization":"Bearer "+token,"Content-Type":"application/json"}
    if origin: headers["Origin"]=origin
    req=urllib.request.Request(base+path,data=json.dumps(data).encode(),headers=headers,method="POST")
    try:
        with urllib.request.urlopen(req,timeout=3) as r: return r.status,json.load(r)
    except urllib.error.HTTPError as e: return e.code,json.load(e)
def snap():
    if os.name!="nt":return None
    from ctypes import wintypes
    p=wintypes.POINT()
    u=ctypes.windll.user32
    if not u.GetCursorPos(ctypes.byref(p)):return None
    return (p.x,p.y,int(u.GetForegroundWindow()))
def get_admin():
    return json.loads(SESSION.read_text(encoding="utf-8"))["admin"]
def send(action):
    admin=get_admin()
    before=snap();code,r=request("/api/send",admin,{"action":action})
    if code!=202:print(json.dumps(r));return 1
    i=r["id"]
    for _ in range(45):
        time.sleep(.25);code,r=request("/api/status",admin,{"id":i})
        if r.get("state")!="pending":
            after=snap()
            if before and after:
                r["os_cursor_unchanged_at_endpoints"]=(before[:2]==after[:2]);r["os_foreground_unchanged_at_endpoints"]=before[2]==after[2]
            print(json.dumps(r,ensure_ascii=False))
            return 0 if r.get("state")=="done" else 2
    print(json.dumps({"state":"unverified","id":i}));return 2
def serve():
    init()
    server=ThreadingHTTPServer(("127.0.0.1",PORT),Handler)
    try:
        if SESSION.exists(): raise RuntimeError("Sesion previa: comprobá que no haya otra instancia; usá cleanup-session solo si está cerrada.")
        with SESSION.open("x",encoding="utf-8") as f:json.dump({"admin":STATE["admin"]},f)
        print("PunteroVerde — abrir en Brave: "+ORIGIN+"/prueba.html",flush=True)
        print("Código de enlace SOLO local y temporal: "+STATE["pair"],flush=True)
        print("CTRL+C para cerrar. Sin logs persistentes.",flush=True)
        try: server.serve_forever()
        except KeyboardInterrupt: pass
    finally:
        server.server_close()
        try:
            if SESSION.exists() and same(get_admin(),STATE["admin"]):SESSION.unlink()
        except Exception: pass
    return 0
def selftest():
    init(); s=ThreadingHTTPServer(("127.0.0.1",0),Handler)
    global ORIGIN
    saved=ORIGIN; ORIGIN=f"http://127.0.0.1:{s.server_port}"
    t=threading.Thread(target=s.serve_forever,daemon=True);t.start()
    A=STATE["admin"];P=STATE["pair"];C="client-uno";D="client-dos"
    def req(path,token,data,origin=None):return request(path,token,data,origin,ORIGIN)
    try:
        assert req("/api/send","wrong",{"action":"click"})[0]==401
        assert req("/api/connect",P,{"client":C},"http://evil.invalid")[0]==403
        assert req("/api/send",A,{"action":"click"})[0]==409
        assert req("/api/connect",P,{"client":C},ORIGIN)[0]==200
        assert req("/api/connect",P,{"client":D},ORIGIN)[0]==409
        assert req("/api/send",A,{"action":"arbitrary"})[0]==400
        assert req("/api/send",A,{"action":"click"},ORIGIN)[0]==403
        code,r=req("/api/send",A,{"action":"click"});assert code==202;i=r["id"]
        assert req("/api/poll",P,{"client":D},ORIGIN)[0]==409
        assert req("/api/poll",P,{"client":C},ORIGIN)[1]["command"]["id"]==i
        assert req("/api/send",A,{"action":"click"})[0]==409
        ack={"client":C,"id":i,"state":"done","green":1}
        assert req("/api/ack",P,ack,ORIGIN)[0]==200
        assert req("/api/ack",P,ack,ORIGIN)[0]==200
        assert req("/api/status",A,{"id":i})[1]["green"]==1
        assert req("/api/poll",P,{"client":C},ORIGIN)[1]["command"] is None
        assert req("/api/disconnect",P,{"client":C},ORIGIN)[0]==200
        assert req("/api/send",A,{"action":"click"})[0]==409
        print("17/17 relay assertions OK; simulated clients only, not a live-browser test")
    finally:s.shutdown();s.server_close();ORIGIN=saved
    return 0
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("action",choices=["serve","move","click","status","selftest","cleanup-session"])
    a=p.parse_args().action
    if a=="serve":sys.exit(serve())
    if a=="selftest":sys.exit(selftest())
    if a=="cleanup-session":
        try:
            http.client.HTTPConnection("127.0.0.1",PORT,timeout=1).connect()
            raise SystemExit("Port occupied; not removing session.")
        except OSError: pass
        if SESSION.exists(): SESSION.unlink()
        sys.exit(0)
    if a=="status": print(json.dumps(request("/api/status",get_admin(),{})[1]));sys.exit(0)
    sys.exit(send(a))
