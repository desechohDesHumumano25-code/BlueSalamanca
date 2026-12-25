"""Muerte brusca con el chat en pequeno y compartiendo; despues, el acceso real, la segunda apertura y el cierre. Uso: prueba_brusco.py CARPETA"""
import ctypes, json, os, subprocess, sys, time
from pathlib import Path
R = Path(__file__).resolve().parents[1]; sys.path.insert(0, str(R / "programa")); sys.dont_write_bytecode = True; T = "Sintetica BSA 7745"
import chat, panel
from ctypes import wintypes as w
U = ctypes.WinDLL("user32"); U.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
if sys.argv[1] == "ventana":
    import tkinter as tk
    r = tk.Tk(); r.title(T); r.geometry("500x300+40+40"); l = tk.Label(r, font=("Arial", 30)); l.pack()
    def f(): l.config(text=f"TOPACIO\n{time.time():.1f}"); r.after(200, f)
    f(); r.mainloop(); sys.exit()
if sys.argv[1] == "comparte":
    panel.AJUSTES = Path(sys.argv[2]) / "aj12.json"; panel.AJUSTES.unlink(missing_ok=True); P = panel.Panel(); P.abrir_chat(); P.ir("lista")
    def ir():
        v = [x for x in P.lista if x[1] == T]
        (P.compartir(*v[0]), P.ir("principal")) if v else (P.motor and P.llenar(), P.root.after(300, ir))
    P.root.after(800, ir); P.root.mainloop(); os._exit(0)
import psutil
ok = []; ver = lambda c, q: (ok.append(bool(c)), print("PASS " if c else "FALLA", q, flush=True)); U.FindWindowW.restype = w.HWND; U.GetForegroundWindow.restype = w.HWND


def esp(f, n):
    fin = time.time() + n
    while time.time() < fin:
        try:
            if f():
                return True
        except (OSError, psutil.Error):
            pass
        time.sleep(.1)
    return False


def est():
    s = chat.Sitio(ctypes.sizeof(chat.Sitio)); U.GetWindowPlacement(w.HWND(h), ctypes.byref(s)); return (s.r.left, s.r.top, s.r.right, s.r.bottom), U.GetWindowLongW(w.HWND(h), -20) & ~0x100


h = chat.buscar(); antes = est(); vivo = lambda: [f for f in panel.VIVO.glob("*")]; reg = lambda: U.GetWindowRgnBox(w.HWND(h), ctypes.byref(w.RECT())); mio = lambda: U.FindWindowW("TkTopLevel", panel.TITULO)
v = subprocess.Popen([sys.executable, "-B", __file__, "ventana"]); c = subprocess.Popen([sys.executable, "-B", __file__, "comparte", sys.argv[1]], stderr=subprocess.DEVNULL)
try:
    ver(esp(lambda: (panel.VIVO / "ahora.jpg").exists() and chat.ANTES.exists() and reg(), 30), "compartiendo y con el chat en pequeno"); fam = psutil.Process(c.pid).children(recursive=True); main = next(p for p in fam if p.cmdline()[-2:] == ["comparte", sys.argv[1]]); main.kill()      # solo el proceso de esta prueba
    ver(esp(lambda: est() == antes and not reg() and not chat.ANTES.exists(), 6), "muerte brusca: la app ChatGPT vuelve sola a como estaba"); ver(esp(lambda: not any(p.is_running() for p in fam), 14), f"terminan solos los {len(fam)} procesos"); ver(esp(lambda: not vivo() and not list(panel.SESION.glob("B*")), 5), "se borra lo ultimo visto")
finally:
    [p.kill() for p in psutil.Process(v.pid).children(recursive=True)]; v.kill()
abrir = lambda: subprocess.run(["cmd", "/c", str(R / "BlueSalamanca.cmd")], cwd="C:\\"); t = time.time(); abrir(); ver(esp(lambda: mio() and U.IsWindowVisible(w.HWND(mio())), 15), f"el acceso abre en {time.time() - t:.1f} s"); a = mio(); abrir(); time.sleep(2.5); n = [p for p in psutil.process_iter(["cmdline"]) if (p.info["cmdline"] or [""])[-1].endswith("\\programa\\panel.py")]; ver(mio() == a and len(n) <= 2, "abrirlo dos veces no lo duplica")
U.PostMessageW(w.HWND(a), 0x10, 0, 0); ver(esp(lambda: not any(p.is_running() for p in n), 10), "cierra del todo"); print(f"TOTAL {sum(ok)} PASS, {len(ok) - sum(ok)} FALLA"); os._exit(not all(ok))
