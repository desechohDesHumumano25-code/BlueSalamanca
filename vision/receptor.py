"""Receptor directo: no escanea carpetas, no replica imágenes ni mantiene historial."""
import argparse,base64,hashlib,math,sys,time,json,stat,os
from pathlib import Path
import lector
def shared_windows(path,limit):
    import ctypes,msvcrt
    from ctypes import wintypes as w
    K=ctypes.WinDLL("kernel32",use_last_error=True)
    K.CreateFileW.argtypes=[w.LPCWSTR,w.DWORD,w.DWORD,w.LPVOID,w.DWORD,w.DWORD,w.HANDLE]
    K.CreateFileW.restype=w.HANDLE;K.CloseHandle.argtypes=[w.HANDLE];K.CloseHandle.restype=w.BOOL
    st=path.lstat()
    if not stat.S_ISREG(st.st_mode) or st.st_size>limit:raise ValueError("invalid")
    h=K.CreateFileW(str(path),0x80000000,7,None,3,0x80,None)
    if h==ctypes.c_void_p(-1).value:raise ctypes.WinError(ctypes.get_last_error())
    try:fd=msvcrt.open_osfhandle(h,os.O_RDONLY|os.O_BINARY)
    except Exception:K.CloseHandle(h);raise
    with os.fdopen(fd,"rb") as f:data=f.read(limit+1)
    if len(data)>limit:raise ValueError("oversize")
    return data
def snapshot(reader,expected_seq=None,expected_sha=None):
    """One immutable copy in RAM, validated at service boundary. No local export."""
    reader.check_stop()
    f=reader.poll()
    if f is None:return None
    if expected_seq is not None and f.seq!=expected_seq:return None
    if expected_sha is not None and f.sha256!=expected_sha:return None
    if hashlib.sha256(f.png).hexdigest()!=f.sha256:return None
    reader.check_stop()
    if not 0<=time.time()-f.captured_utc<=reader.max_age:return None
    reader.check_stop()
    return f

def snapshot_json(reader,frame):
    """Serialize a verified immutable frame; STOP/age immediately before dispatch."""
    reader.check_stop()
    if hashlib.sha256(frame.png).hexdigest()!=frame.sha256:return None
    payload=json.dumps({"seq":frame.seq,"sha256":frame.sha256,
                        "received_utc_epoch":frame.captured_utc,"png_base64":base64.b64encode(frame.png).decode("ascii")})
    if not 0<=time.time()-frame.captured_utc<=reader.max_age:return None
    reader.check_stop()
    return payload

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("session");p.add_argument("--duration",required=True,type=float)
    p.add_argument("--snapshot",action="store_true",help="una respuesta JSON con PNG base64 (sin disco)")
    p.add_argument("--seq",type=int);p.add_argument("--sha256")
    p.add_argument("--max-age",type=float,default=3)
    a=p.parse_args()
    if not math.isfinite(a.duration) or a.duration<=0:p.error("duración positiva finita")
    if (a.seq is None)!=(a.sha256 is None) or (a.seq is not None and not a.snapshot):p.error("--seq y --sha256 juntos, solo en modo snapshot")
    if not math.isfinite(a.max_age) or a.max_age<=0:p.error("max-age positiva finita")
    if sys.platform=="win32":lector.limited=shared_windows
    r=lector.Reader(Path(a.session),a.max_age);end=time.monotonic()+a.duration
    if a.snapshot:
        try:
            while time.monotonic()<end:
                f=snapshot(r,a.seq,a.sha256)
                if f:
                    response=snapshot_json(r,f)
                    if response is not None:
                        r.check_stop()
                        if time.monotonic()>=end or not 0<=time.time()-f.captured_utc<=r.max_age:break
                        print(response,flush=True)
                        return 0
                time.sleep(.04)
        except (lector.Stopped,KeyboardInterrupt):pass
        finally:r.revoke()
        print("SIN SNAPSHOT FRESCO / STOP",file=sys.stderr)
        return 2
    print("SESSION",r.folder,flush=True)
    try:
        while time.monotonic()<end:
            f=r.poll()
            if f:
                r.check_stop()
                print(json.dumps({"seq":f.seq,"age_ms":f.age_ms,"sha256":f.sha256,"received_utc_epoch":f.captured_utc,"image_best_effort":str(r.folder/"latest.png")}),flush=True)
            time.sleep(.04)
    except (lector.Stopped,KeyboardInterrupt):print("STOP",flush=True)
    finally:r.revoke()
    print("END",flush=True)
if __name__=="__main__":raise SystemExit(main())
