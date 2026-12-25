"""Reader experimental, español. Sin dependencias, sin acceso de red; sesión explícita."""
import argparse, hashlib, json, math, os, stat, time, threading
from pathlib import Path
from dataclasses import dataclass

PNG=b'\x89PNG\r\n\x1a\n'
MAX_PNG=16*1024*1024
MAX_META=8192

@dataclass(frozen=True)
class Frame:
    png: bytes
    seq: int
    sha256: str
    captured_utc: float
    read_utc: float
    age_ms: float

class Stopped(Exception):pass

def limited(path, limit):
    # Own local fixture only; reject symlink and files exceeding limit.
    st=path.lstat()
    if not stat.S_ISREG(st.st_mode) or st.st_size>limit:raise ValueError("archivo no regular o demasiado grande")
    with path.open('rb') as f:
        data=f.read(limit+1)
    if len(data)>limit:raise ValueError("archivo demasiado grande")
    return data

class Reader:
    def __init__(self, session, max_age):
        if not math.isfinite(max_age) or max_age<=0:raise ValueError("max_age finita positiva")
        self.folder=Path(session).resolve(strict=True)
        if not self.folder.is_dir():raise ValueError("sesión inválida")
        self.max_age=max_age;self.last_seq=0;self.last_hash=None
        self.revoked=False;self.lock=threading.RLock()
        self.metadata_reads=0;self.png_reads=0;self.png_bytes=0
    def check_stop(self):
        if self.revoked or (self.folder/'STOP').exists():
            self.revoked=True;raise Stopped("STOP: sesión revocada")
    def revoke(self):
        # Local reader revocation latched; never delete producer files.
        self.revoked=True
    def _manifest(self):
        self.metadata_reads+=1
        m=json.loads(limited(self.folder/'latest.json',MAX_META))
        seq=m['seq'];sha=m['sha256'];capt=m['received_utc_epoch']
        if type(seq) is not int or seq<1 or not isinstance(sha,str) or len(sha)!=64 or any(c not in '0123456789abcdef' for c in sha):raise ValueError("metadata inválida")
        if type(capt) not in (float,int) or not math.isfinite(capt):raise ValueError("timestamp inválido")
        return seq,sha,capt
    def poll(self):
        with self.lock:
            self.check_stop()
            try:
                seq,sha,capt=self._manifest()
                age=time.time()-capt
                if not 0<=age<=self.max_age or seq<=self.last_seq or sha==self.last_hash:
                    self.check_stop();return None
                self.check_stop()
                data=limited(self.folder/'latest.png',MAX_PNG)
                self.png_reads+=1;self.png_bytes+=len(data)
                if not data.startswith(PNG) or hashlib.sha256(data).hexdigest()!=sha:return None
                # Producer may replace between manifest and image read.
                if self._manifest()!=(seq,sha,capt):return None
                now=time.time();age=now-capt
                if not 0<=age<=self.max_age:return None
                self.check_stop()
            except (OSError,ValueError,TypeError,KeyError):
                self.check_stop();return None
            self.last_seq=seq;self.last_hash=sha
            self.check_stop()
            return Frame(data,seq,sha,capt,now,round(age*1000,2))
    def batch(self,count,seconds,interval=.05):
        if count not in (2,3,4) or not math.isfinite(seconds) or seconds<=0 or not .025<=interval<=1:raise ValueError("2–4 fotos, plazo positivo e intervalo 25 ms–1 s")
        with self.lock:
            deadline=time.monotonic()+seconds;frames=[]
            while len(frames)<count and time.monotonic()<deadline:
                self.check_stop()
                frame=self.poll()
                if frame: frames.append(frame)
                if len(frames)<count:time.sleep(min(interval,max(0,deadline-time.monotonic())))
            self.check_stop()
            # Past frames in a bounded batch are opt-in and may expire before its return.
            frames=[f for f in frames if 0<=time.time()-f.captured_utc<=self.max_age]
            self.check_stop()
            return tuple(frames)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('session');p.add_argument('--duration',required=True,type=float)
    p.add_argument('--batch',choices=[1,2,3,4],default=1);p.add_argument('--max-age',type=float,default=3)
    a=p.parse_args()
    if not math.isfinite(a.duration) or a.duration<=0:p.error('duración finita positiva elegida por el usuario')
    r=Reader(a.session,a.max_age);end=time.monotonic()+a.duration
    try:
        while time.monotonic()<end:
            if a.batch==1:
                f=r.poll();frames=(f,) if f else ();time.sleep(.05)
            else:frames=r.batch(a.batch,min(a.max_age,end-time.monotonic()))
            r.check_stop()
            for f in frames:
                print(json.dumps({k:v for k,v in f.__dict__.items() if k!='png'}),flush=True)
    except (Stopped,KeyboardInterrupt):print("STOP: lector revocado; no se devuelven más fotos.")
    finally:r.revoke()
if __name__=='__main__':main()
