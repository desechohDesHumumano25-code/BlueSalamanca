#!/usr/bin/env python3
"""Laboratorio local, sintético e independiente. Python 3.8+, sin dependencias."""
import argparse, math, hashlib, json, os, secrets, struct, tempfile, threading, time, uuid, zlib
from pathlib import Path

PNG_SIG = b'\x89PNG\r\n\x1a\n'
DIGITS = ("abcdef", "bc", "abdeg", "abcdg", "bcfg", "acdfg", "acdefg", "abc", "abcdefg", "abcdfg")
SEGMENTS = {"a": (8,2,34,6), "b": (34,4,38,29), "c": (34,31,38,56), "d": (8,54,34,58), "e": (4,31,8,56), "f": (4,4,8,29), "g": (8,28,34,32)}

def png_code(code=None):
    """PNG RGB con código solo en píxeles, sin texto ni metadatos identificadores."""
    code = code if code is not None else ''.join(str(secrets.randbelow(10)) for _ in range(5))
    if len(code)!=5 or any(c not in "0123456789" for c in code):
        raise ValueError("código: cinco dígitos")
    w,h,scale=500,190,2
    rgb=bytearray(bytes((18,30,39))*(w*h))
    for i,n in enumerate(code):
        for seg in DIGITS[int(n)]:
            x0,y0,x1,y1=SEGMENTS[seg]
            left,top=27+i*92,35
            for y in range(top+y0*scale,top+y1*scale):
                for x in range(left+x0*scale,left+x1*scale):
                    off=(y*w+x)*3
                    rgb[off:off+3]=bytes((235,255,130))
    raw=b''.join(b'\x00'+rgb[y*w*3:(y+1)*w*3] for y in range(h))
    def chunk(kind,payload):
        body=kind+payload
        return struct.pack(">I",len(payload))+body+struct.pack(">I",zlib.crc32(body)&0xffffffff)
    return PNG_SIG+chunk(b'IHDR',struct.pack(">IIBBBBB",w,h,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(raw,6))+chunk(b'IEND',b'')

def valid_age(value):
    return isinstance(value,(float,int)) and math.isfinite(value) and value>0

class Latest:
    """Un solo frame; reloj monotónico; bloqueo tras STOP, secuencia y deduplicación exacta."""
    def __init__(self, clock=time.monotonic):
        self.clock=clock; self.source="synthetic"; self.lock=threading.Lock(); self.frame=None; self.seq=0; self.closed=False; self.drops=0; self.dupes=0
    def offer(self, data, received_at=None):
        if not isinstance(data,bytes) or not data.startswith(PNG_SIG) or len(data)>16*1024*1024:
            raise ValueError("se requiere PNG acotado")
        digest=hashlib.sha256(data).hexdigest()
        at=self.clock() if received_at is None else received_at
        with self.lock:
            if self.closed: return False
            if not math.isfinite(at) or at>self.clock()+0.1 or (self.frame and at<self.frame[2]):
                self.drops+=1; return False
            if self.frame and self.frame[1]==digest:
                self.dupes+=1; return False
            self.seq+=1
            self.frame=(data,digest,at,self.seq,time.time()-(self.clock()-at))
            return True
    def get(self,max_age=3.0):
        if not valid_age(max_age):raise ValueError("max_age finita y positiva")
        with self.lock:
            if self.closed or not self.frame: return None
            data,digest,at,seq,utc=self.frame
            age=self.clock()-at
            if age<0 or age>max_age:return None
            return data,{"seq":seq,"sha256":digest,"age_ms":round(age*1000,2),"received_utc_epoch":utc,"bytes":len(data),"duplicates":self.dupes,"discarded":self.drops,"source":self.source}
    def stop(self):
        with self.lock:
            self.closed=True; self.frame=None

def atomic_write(path,data):
    fd,tmp=tempfile.mkstemp(prefix=".bluelab-",suffix=".tmp",dir=str(path.parent))
    try:
        with os.fdopen(fd,"wb") as f:
            f.write(data); f.flush(); os.fsync(f.fileno())
        deadline = time.monotonic() + 0.25
        delay = 0.002
        while True:
            try:
                os.replace(tmp, path)
                break
            except PermissionError as exc:
                if os.name != "nt" or getattr(exc, "winerror", None) not in (5,32,33):
                    raise
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    raise
                time.sleep(min(delay, remaining))
                delay = min(delay * 2, 0.02)
    finally:
        if os.path.exists(tmp): os.unlink(tmp)

def atomic_json(path,obj):
    atomic_write(path,json.dumps(obj,ensure_ascii=False,separators=(",",":")).encode("utf-8"))

def export_synthetic(folder, pair):
    data,meta=pair
    # Único archivo de imagen; lector contrasta el hash para detectar carreras.
    atomic_write(folder/"latest.png",data)
    atomic_json(folder/"latest.json",meta)

def inspect_synthetic(folder,max_age=3):
    if not valid_age(max_age):raise ValueError("max_age finita y positiva")
    folder=Path(folder)
    if (folder/"STOP").exists(): return None
    for _ in range(3):
        try:
            meta=json.loads((folder/"latest.json").read_text(encoding="utf-8"))
            data=(folder/"latest.png").read_bytes()
        except (OSError, ValueError): return None
        try:age=time.time()-meta["received_utc_epoch"]
        except (KeyError,TypeError):return None
        if not math.isfinite(age) or age<0 or age>max_age:return None
        if hashlib.sha256(data).hexdigest()==meta["sha256"]:
            if (folder/"STOP").exists(): return None
            return dict(meta, age_ms_utc=round(age*1000,2))
        time.sleep(0.015)
    return None

class Session:
    """STOP is a one-way gate shared by the publication and shutdown paths."""
    def __init__(self, folder, cache):
        self.folder=Path(folder); self.cache=cache
        self.stopped=threading.Event(); self.publish_lock=threading.Lock()
    def publish(self,pair):
        with self.publish_lock:
            if self.stopped.is_set() or (self.folder/"STOP").exists():return False
            export_synthetic(self.folder,pair)
            return not self.stopped.is_set() and not (self.folder/"STOP").exists()
    def invalidate(self):
        self.stopped.set()
        self.cache.stop()
        atomic_write(self.folder/"STOP", b"sesion invalidada\n")
    def stop(self):
        self.invalidate()
        with self.publish_lock:
            for name in ("latest.png","latest.json"):
                try:(self.folder/name).unlink()
                except FileNotFoundError:pass

class NativeStop:
    """Backend stop and polling off UI; deadline independent of both native calls."""
    def __init__(self, control, timeout=3., on_timeout=None):
        self.control=control;self.timeout=timeout;self.on_timeout=on_timeout
        self.confirmed=threading.Event();self.expired=threading.Event()
    def start(self):
        def worker():
            try:
                self.control.stop()
                while not self.expired.is_set():
                    if self.control.is_finished():
                        self.confirmed.set();return
                    time.sleep(.05)
            except Exception:pass
        def watchdog():
            if not self.confirmed.wait(self.timeout):
                self.expired.set()
                if self.on_timeout:self.on_timeout()
        threading.Thread(target=watchdog,daemon=True).start()
        threading.Thread(target=worker,daemon=True).start()

def fixture(parent,duration,interval):
    parent=Path(parent)
    if not parent.is_dir():raise ValueError("la carpeta de salida debe existir")
    folder=Path(tempfile.mkdtemp(prefix="BlueLab-sintetico-",dir=str(parent)))
    print("SESIÓN SINTÉTICA:",folder,flush=True)
    print("Abre latest.png durante la ejecución. STOP: Ctrl+C o crea un archivo vacío STOP en esta sesión.",flush=True)
    cache=Latest(); session=Session(folder,cache); deadline=time.monotonic()+duration
    try:
        while time.monotonic()<deadline and not (folder/"STOP").exists():
            cache.offer(png_code())
            pair=cache.get()
            if pair:
                session.publish(pair)
                print("FRAME",pair[1]["seq"],"edad local ms",pair[1]["age_ms"],flush=True)
            wait_until=min(time.monotonic()+interval,deadline)
            while time.monotonic()<wait_until and not (folder/"STOP").exists():
                time.sleep(min(0.05,max(0,wait_until-time.monotonic())))
    except KeyboardInterrupt:
        pass
    finally:
        session.stop()
        print("STOP: sesión invalidada, imagen y metadatos efímeros eliminados.",flush=True)
    return folder

def selftest():
    from tempfile import TemporaryDirectory
    class Clock:
        value=10.
        def __call__(self):return self.value
    clock=Clock(); b=Latest(clock)
    a=png_code("01234"); c=png_code("56789")
    n=0
    def check(ok,label):
        nonlocal n
        if not ok:raise AssertionError(label)
        n+=1;print("PASS",label)
    check(a!=c and a.startswith(PNG_SIG),"PNG sintético distinto")
    check(b.get() is None,"sin frame por defecto")
    check(b.offer(a),"acepta primer frame")
    check(b.get()[1]["seq"]==1,"seq inicial")
    clock.value+=0.2
    check(not b.offer(a) and b.dupes==1,"deduplicación exacta no rejuvenece")
    check(b.offer(c) and b.get()[0]==c and b.get()[1]["seq"]==2,"latest-only reemplaza frame")
    check(not b.offer(a,received_at=10.1) and b.drops==1,"descarta llegada con reloj viejo")
    clock.value+=5
    check(b.get() is None,"rechazo antigüedad")
    check(b.offer(a),"nueva imagen válida")
    b.stop()
    check(b.get() is None and not b.offer(c),"STOP elimina frame y rechaza nuevos")
    with TemporaryDirectory() as tmp:
        folder=Path(tmp)
        fresh=Latest();fresh.offer(a);export_synthetic(folder,fresh.get())
        check(inspect_synthetic(folder) is not None,"lectura con hash y edad")
        atomic_write(folder/"latest.png",c)
        check(inspect_synthetic(folder) is None,"hash inconsistente se rechaza")
        export_synthetic(folder,fresh.get())
        atomic_write(folder/"STOP",b"STOP")
        check(inspect_synthetic(folder) is None,"STOP invalida exportación")
        for bad in (0,-1,float("inf"),float("nan")):
            try:inspect_synthetic(folder,bad)
            except ValueError:pass
            else:raise AssertionError("edad inválida")
        check(True,"edades no finitas o no positivas rechazadas")
    with TemporaryDirectory() as tmp:
        folder=Path(tmp); fresh=Latest();fresh.offer(a);gate=Session(folder,fresh)
        pair=fresh.get();gate.publish(pair);gate.stop()
        check(not gate.publish(pair) and inspect_synthetic(folder) is None,"STOP rechaza publicación tardía")
        check(not (folder/"latest.png").exists(),"STOP limpia datos efímeros")
    with TemporaryDirectory() as tmp:
        folder=Path(tmp); fresh=Latest();fresh.offer(a);gate=Session(folder,fresh);pair=fresh.get()
        # Writer in flight, deliberately stalled before commit.
        entered=threading.Event(); release=threading.Event()
        original=globals()["export_synthetic"]
        def delayed(*args):
            entered.set();release.wait(2);original(*args)
        globals()["export_synthetic"]=delayed
        writer=threading.Thread(target=gate.publish,args=(pair,));writer.start()
        assert entered.wait(1)
        stopper=threading.Thread(target=gate.stop);stopper.start()
        deadline=time.monotonic()+1
        while not (folder/"STOP").exists() and time.monotonic()<deadline:time.sleep(.005)
        check(gate.stopped.is_set() and (folder/"STOP").exists() and inspect_synthetic(folder) is None,"STOP invalida incluso con publicación en vuelo")
        release.set();writer.join(1);stopper.join(1);globals()["export_synthetic"]=original
        check(not writer.is_alive() and not stopper.is_alive() and not gate.publish(pair) and not (folder/"latest.png").exists(),"carrera STOP no deja salida válida")
    class Blocked:
        def stop(self):threading.Event().wait(2)
        def is_finished(self):return False
    nativ=NativeStop(Blocked(),.1); nativ.start()
    check(nativ.expired.wait(1) and not nativ.confirmed.is_set(),"watchdog independiente de stop bloqueado")
    class Done:
        def stop(self):pass
        def is_finished(self):return True
    nativ=NativeStop(Done(),.5); nativ.start()
    check(nativ.confirmed.wait(1) and not nativ.expired.is_set(),"confirmación nativa simulada")
    print(f"TOTAL {n}/{n} PASS; todos sintéticos/archivos temporales, sin captura Windows ni Dot.")
def main():
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest="cmd",required=True)
    sub.add_parser("selftest")
    f=sub.add_parser("fixture");f.add_argument("--out-dir",default=".");f.add_argument("--duration",type=float,default=30);f.add_argument("--interval",type=float,default=2)
    i=sub.add_parser("inspect");i.add_argument("session");i.add_argument("--max-age",type=float,default=3)
    a=p.parse_args()
    if a.cmd=="selftest":selftest()
    elif a.cmd=="fixture":
        if not 1<=a.duration<=300 or not 0.2<=a.interval<=5: p.error("duration 1..300 e interval 0.2..5")
        fixture(a.out_dir,a.duration,a.interval)
    elif a.cmd=="inspect":
        if not valid_age(a.max_age):p.error("max-age finita y positiva")
        result=inspect_synthetic(a.session,a.max_age)
        print(json.dumps(result,ensure_ascii=False))
        if result is None:raise SystemExit(2)
if __name__=="__main__":main()
