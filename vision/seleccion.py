"""Consent and pinned identity gate, platform-neutral for tests."""
from dataclasses import dataclass
import math,time,threading
@dataclass(frozen=True)
class Identity:
    hwnd:int; pid:int; tid:int; created:int; image:str
class Selection:
    def __init__(self, probe, clock=time.monotonic):
        self.probe=probe;self.clock=clock;self.selected=None;self.deadline=None
        self.revoked=threading.Event();self.lock=threading.RLock()
    def choose(self,hwnd):
        with self.lock:
            if self.revoked.is_set() or self.deadline is not None:raise ValueError("sesion no reutilizable")
            self.selected=self.probe(hwnd)
            if self.selected is None or not self.selected.hwnd:raise ValueError("ventana no elegible")
            return self.selected
    def start(self,seconds):
        with self.lock:
            if self.revoked.is_set() or self.deadline is not None or self.selected is None:raise ValueError("requiere seleccion nueva")
            if seconds is not None and (not math.isfinite(seconds) or seconds<=0):raise ValueError("duracion positiva finita")
            if self.probe(self.selected.hwnd)!=self.selected or self.revoked.is_set():self.revoke();raise ValueError("identidad cambio o STOP")
            self.deadline=float("inf") if seconds is None else self.clock()+seconds
    def allowed(self):
        with self.lock:
            if self.revoked.is_set():return False
            if self.deadline is None:return False
            try:valid=self.clock()<self.deadline and self.probe(self.selected.hwnd)==self.selected
            except Exception:valid=False
            if not valid or self.revoked.is_set() or self.clock()>=self.deadline:
                self.revoke();return False
            return True
    def revoke(self):self.revoked.set()


def start_native(gate, backend, native, stop_exists, revoke):
    """Keep late-arriving native control for shutdown; never authorize it."""
    if not gate.allowed() or stop_exists():
        revoke("STOP antes de start");return False
    native["control"]=backend.start_free_threaded()
    if not gate.allowed() or stop_exists():
        revoke("STOP durante start");return False
    return True
