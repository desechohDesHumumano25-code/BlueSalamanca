"""Fixed, bounded local rendezvous. No scanning, network, auto capture or service."""
import ctypes,hashlib,json,math,os,re,stat,sys,threading,time,uuid
from pathlib import Path
from laboratorio import atomic_json
from lector import Stopped
from receptor import shared_windows,snapshot,snapshot_json
import lector

POINTER="sesion_activa.json";MARKER="sesion_id.json";LEASE=3.0
ROOT=Path(__file__).resolve().parent
ID_RE=re.compile(r"[0-9a-f]{32}\Z")
def same_root(root,p):
    """Single child and no reparse points. Trusted per-user lab directory."""
    root=Path(root).resolve(strict=True)
    p=Path(p)
    st=p.lstat()
    if stat.S_ISLNK(st.st_mode) or getattr(st,"st_file_attributes",0)&0x400:
        raise Stopped("reparse/symlink")
    if p.resolve(strict=True).parent!=root:raise Stopped("ruta fuera de laboratorio")
    return st
def read_json(root,p):
    st=same_root(root,p)
    if not stat.S_ISREG(st.st_mode) or st.st_size>8192:raise Stopped("manifest inválido")
    data=shared_windows(p,8192) if sys.platform=="win32" else lector.limited(p,8192)
    return json.loads(data)

class Instance:
    """One producer UI per resolved installation (Windows named mutex, Linux test flock)."""
    def __init__(self,root):
        self.root=Path(root).resolve(strict=True);self.owned=False;self.handle=None
    def __enter__(self):
        if sys.platform=="win32":
            from ctypes import wintypes as w
            k=ctypes.WinDLL("kernel32",use_last_error=True)
            k.CreateMutexW.argtypes=[w.LPVOID,w.BOOL,w.LPCWSTR];k.CreateMutexW.restype=w.HANDLE
            k.CloseHandle.argtypes=[w.HANDLE];k.CloseHandle.restype=w.BOOL
            k.ReleaseMutex.argtypes=[w.HANDLE];k.ReleaseMutex.restype=w.BOOL
            h=k.CreateMutexW(None,True,"Local\\BlueSalamancaVision_"+hashlib.sha256(os.path.normcase(str(self.root)).encode()).hexdigest())
            err=ctypes.get_last_error()
            if not h:raise Stopped("no se pudo reservar instancia")
            if err==183:
                k.CloseHandle(h);raise Stopped("ya existe una instancia de visión")
            self.handle=h;self.kernel=k
        else:
            import fcntl
            f=(self.root/".vision_instance.lock").open("a+b")
            try:fcntl.flock(f,fcntl.LOCK_EX|fcntl.LOCK_NB)
            except OSError:f.close();raise Stopped("ya existe una instancia de visión")
            self.handle=f
        self.owned=True
        try:atomic_json(self.root/POINTER,{"version":1,"status":"revoked"})
        except Exception:self.__exit__(None,None,None);raise
        return self
    def __exit__(self,*_):
        if self.owned:
            try:atomic_json(self.root/POINTER,{"version":1,"status":"revoked"})
            except OSError:pass
        self.owned=False
        if self.handle is None:return
        if sys.platform=="win32":
            self.kernel.ReleaseMutex(self.handle);self.kernel.CloseHandle(self.handle)
        else:self.handle.close()
        self.handle=None

def process_birth(pid):
    if sys.platform!="win32":raise Stopped("verificación de proceso solo Windows")
    from ctypes import wintypes as w
    k=ctypes.WinDLL("kernel32",use_last_error=True)
    k.OpenProcess.argtypes=[w.DWORD,w.BOOL,w.DWORD];k.OpenProcess.restype=w.HANDLE
    k.CloseHandle.argtypes=[w.HANDLE];k.CloseHandle.restype=w.BOOL
    k.GetProcessTimes.argtypes=[w.HANDLE]+[ctypes.POINTER(w.FILETIME)]*4;k.GetProcessTimes.restype=w.BOOL
    k.GetExitCodeProcess.argtypes=[w.HANDLE,ctypes.POINTER(w.DWORD)];k.GetExitCodeProcess.restype=w.BOOL
    h=k.OpenProcess(0x1000,False,pid)
    if not h:raise Stopped("proceso no disponible")
    try:
        ts=[w.FILETIME() for _ in range(4)];exitcode=w.DWORD()
        if not k.GetProcessTimes(h,*map(ctypes.byref,ts)) or not k.GetExitCodeProcess(h,ctypes.byref(exitcode)) or exitcode.value!=259:raise Stopped("proceso no vivo")
        return (ts[0].dwHighDateTime<<32)|ts[0].dwLowDateTime
    finally:k.CloseHandle(h)

def identity_tuple(ident):
    return [ident.hwnd,ident.pid,ident.tid,ident.created]

class Announcement:
    def __init__(self,instance,gate,birth=process_birth):
        if not instance.owned:raise Stopped("sin reserva")
        self.instance=instance;self.gate=gate;self.id=uuid.uuid4().hex
        self.folder=instance.root/("BlueLab-WGC-selected-"+self.id)
        self.folder.mkdir()
        self.lock=threading.Lock();self.revoked=threading.Event();self.active=False
        self.info={"version":1,"id":self.id,"generation":self.id,"relative":self.folder.name,
                   "pid":os.getpid(),"birth":birth(os.getpid()),"target":identity_tuple(gate.selected)}
        atomic_json(self.folder/MARKER,self.info)
    def renew(self):
        with self.lock:
            if not self.instance.owned or self.revoked.is_set() or not self.gate.allowed() or (self.folder/"STOP").exists():return False
            if self.active:
                prior=read_json(self.instance.root,self.instance.root/POINTER)
                if prior.get("id")!=self.id or prior.get("status")!="active":return False
            if self.revoked.is_set():return False
            now=time.time();remaining=self.gate.deadline-time.monotonic()
            if remaining<=0:return False
            data=dict(self.info,status="active",heartbeat=now,expires=None if math.isinf(remaining) else now+remaining)
            atomic_json(self.instance.root/POINTER,data)
            self.active=True
            return not self.revoked.is_set()
    def revoke(self):
        self.revoked.set()
        with self.lock:
            if not self.instance.owned or not self.active:return
            try:prior=read_json(self.instance.root,self.instance.root/POINTER)
            except (OSError,ValueError,Stopped):return
            if prior.get("id")==self.id:atomic_json(self.instance.root/POINTER,dict(self.info,status="revoked"))
            self.active=False

def verify_pointer(root,verify_target,verify_birth=process_birth):
    root=Path(root).resolve(strict=True)
    try:
        value=read_json(root,root/POINTER)
        if value.get("version")!=1 or value.get("status")!="active":raise Stopped("sin sesión activa")
        sid=value["id"]
        if not isinstance(sid,str) or not ID_RE.fullmatch(sid) or value["generation"]!=sid or value["relative"]!="BlueLab-WGC-selected-"+sid:raise Stopped("identificador/ruta inválidos")
        folder=root/value["relative"];st=same_root(root,folder)
        if not stat.S_ISDIR(st.st_mode):raise Stopped("no es sesión")
        marker=read_json(folder,folder/MARKER)
        fields=("version","id","generation","relative","pid","birth","target")
        if any(marker.get(k)!=value[k] for k in fields):raise Stopped("identidad de sesión distinta")
        if (folder/"STOP").exists():raise Stopped("STOP")
        now=time.time();hb=value["heartbeat"];exp=value["expires"]
        if type(hb) not in (int,float) or not math.isfinite(hb) or not 0<=now-hb<=LEASE:raise Stopped("heartbeat vencido")
        if exp is not None and (type(exp) not in (int,float) or not math.isfinite(exp) or now>=exp):raise Stopped("duración vencida")
        if type(value["pid"]) is not int or value["pid"]<=0 or type(value["birth"]) is not int or value["birth"]<=0 or verify_birth(value["pid"])!=value["birth"]:raise Stopped("proceso cambió")
        t=value["target"]
        if not isinstance(t,list) or len(t)!=4 or any(type(x) is not int or x<=0 for x in t) or not verify_target(t):raise Stopped("ventana cambió")
        if (folder/"STOP").exists():raise Stopped("STOP")
        return value,folder
    except (OSError,ValueError,KeyError,TypeError,AttributeError) as e:raise Stopped("anuncio no válido") from e

def active_snapshot(root,verify_target,verify_birth=process_birth,max_age=3,expected_id=None):
    first,folder=verify_pointer(root,verify_target,verify_birth)
    if expected_id is not None and first["id"]!=expected_id:raise Stopped("generation changed")
    if sys.platform=="win32":lector.limited=shared_windows
    # No image paths outside this exact generation; absent frames are normal.
    try:
        for name in ("latest.png","latest.json"):
            if not stat.S_ISREG(same_root(folder,folder/name).st_mode):raise Stopped("frame inválido")
    except FileNotFoundError:return None
    r=lector.Reader(folder,max_age)
    def recheck():
        later,f2=verify_pointer(root,verify_target,verify_birth)
        if later["id"]!=first["id"] or f2!=folder:raise Stopped("generación cambió")
        r.check_stop()
    try:
        f=snapshot(r)
        if f is None:return None
        recheck();response=snapshot_json(r,f)
        if response is None:return None
        data=json.loads(response);data["session_id"]=first["id"]
        age=time.time()-f.captured_utc
        data["age_ms"]=round(age*1000);data["fresco"]=age<=3
        payload=json.dumps(data,separators=(",",":"))
        recheck()
        if not 0<=time.time()-f.captured_utc<=r.max_age:return None
        return payload
    finally:r.revoke()
