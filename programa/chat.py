"""Chat: la app ChatGPT de Windows en pequeno, siempre encima, sin su barra de menus. Solo cambia tamano, sitio y aspecto de la ventana.
No lee el chat, no escribe en el, no toca claves. Al cerrar, la app vuelve a como estaba; tambien si el programa muere de golpe."""
import ctypes, json, os, time
from ctypes import wintypes as w
from pathlib import Path
import tkinter as tk
import textos
from burbuja import pantalla, sin_foco, traspasar
from textos import T

ANTES = Path(__file__).resolve().parents[1] / "datos" / "chat_antes.json"
TINTAS = {"Noche": ("#181818", "#edf2f7", "#9aa4b2", "#3a3a3a", "#5a5a5a", "#2b2b2b", "#2f5d8c"), "Día": ("#f3f3f3", "#16202b", "#55606e", "#dcdcdc", "#a3a3a3", "#d8d8d8", "#b4d3f3")}      # fondo, texto, tenue, activo, tirador, carril, marcado
ANCHO, ALTO, MENU, BARRA = 480, 600, 36, 30      # medidas al 100 %; 480 x 600 es el minimo de la app
U = ctypes.WinDLL("user32"); K = ctypes.WinDLL("kernel32", use_last_error=True); G = ctypes.WinDLL("gdi32")
U.GetWindowThreadProcessId.argtypes = [w.HWND, ctypes.POINTER(w.DWORD)]; K.OpenProcess.restype = w.HANDLE; K.CloseHandle.argtypes = [w.HANDLE]; K.QueryFullProcessImageNameW.argtypes = [w.HANDLE, w.DWORD, w.LPWSTR, ctypes.POINTER(w.DWORD)]
U.SetWindowPos.argtypes = [w.HWND, w.HWND] + [ctypes.c_int] * 4 + [w.UINT]; U.GetWindowLongW.argtypes = [w.HWND, ctypes.c_int]; U.GetWindowLongW.restype = ctypes.c_long; U.SetWindowLongW.argtypes = [w.HWND, ctypes.c_int, ctypes.c_long]
U.SetLayeredWindowAttributes.argtypes = [w.HWND, w.DWORD, ctypes.c_ubyte, w.DWORD]; U.SetWindowRgn.argtypes = [w.HWND, w.HANDLE, w.BOOL]; G.CreateRectRgn.restype = w.HANDLE
for _f in ("IsWindow", "IsIconic", "IsZoomed", "IsWindowVisible", "GetWindowTextLengthW", "GetDpiForWindow"):
    getattr(U, _f).argtypes = [w.HWND]
U.ShowWindow.argtypes = [w.HWND, ctypes.c_int]; U.GetWindowRect.argtypes = [w.HWND, ctypes.POINTER(w.RECT)]; U.SetForegroundWindow.argtypes = [w.HWND]; U.GetAncestor.argtypes = [w.HWND, w.UINT]; U.GetAncestor.restype = w.HWND
CB = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM); QUIETO = 0x10; NOMOVER = 0x13


class Sitio(ctypes.Structure):
    _fields_ = [("n", w.UINT), ("f", w.UINT), ("s", w.UINT), ("a", w.POINT), ("b", w.POINT), ("r", w.RECT)]


U.GetWindowPlacement.argtypes = U.SetWindowPlacement.argtypes = [w.HWND, ctypes.POINTER(Sitio)]


def programa(h):
    p = w.DWORD(); U.GetWindowThreadProcessId(h, ctypes.byref(p)); j = K.OpenProcess(0x1000, False, p.value); b = ctypes.create_unicode_buffer(520); n = w.DWORD(520)
    if j:
        K.QueryFullProcessImageNameW(j, 0, b, ctypes.byref(n)); K.CloseHandle(j)
    return Path(b.value).name.lower()


def buscar():
    """La ventana principal de la app: la mas grande con titulo ChatGPT."""
    r = []

    def ver(h, _):
        if U.IsWindowVisible(h) and U.GetWindowTextLengthW(h) and programa(h) == "chatgpt.exe":
            t = ctypes.create_unicode_buffer(64); U.GetWindowTextW(w.HWND(h), t, 64); s = Sitio(ctypes.sizeof(Sitio)); U.GetWindowPlacement(h, ctypes.byref(s))
            if s.r.right - s.r.left >= 400:
                r.append((t.value == "ChatGPT", (s.r.right - s.r.left) * (s.r.bottom - s.r.top), h))
        return True
    U.EnumWindows(CB(ver), 0); return max(r)[2] if r else None


def rect(h):
    r = w.RECT(); U.GetWindowRect(h, ctypes.byref(r)); return r.left, r.top, r.right - r.left, r.bottom - r.top


def pid_de(h):
    p = w.DWORD(); U.GetWindowThreadProcessId(h, ctypes.byref(p)); return p.value


def devolver(v, minimizar):
    """Deja la ventana de la app como estaba antes."""
    h = v["h"]
    if U.IsWindow(h) and pid_de(h) == v["pid"]:
        U.SetWindowRgn(h, None, True); U.SetLayeredWindowAttributes(h, 0, 255, 2); U.SetWindowLongW(h, -20, v["ex"]); U.SetWindowPos(h, -1 if v["ex"] & 8 else -2, 0, 0, 0, 0, NOMOVER)
        s = Sitio(ctypes.sizeof(Sitio)); U.GetWindowPlacement(h, ctypes.byref(s)); s.r = w.RECT(*v["r"]); s.s = 3 if v["s"] == 3 else 1; s.f = 0; U.SetWindowPlacement(h, ctypes.byref(s)); U.SetWindowPos(h, None, 0, 0, 0, 0, 0x37)
        if minimizar:
            U.ShowWindow(h, 6)
    ANTES.unlink(missing_ok=True)


def recuperar():
    """Tras un cierre brusco: si la app quedo recortada, la devuelve."""
    try:
        v = json.loads(ANTES.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return
    devolver(v, False)


class Chat:
    def __init__(self, raiz, aj, nombre, avisar):
        self.raiz, self.aj, self.nombre, self.avisar = raiz, aj, nombre, avisar; self.h = None; self.r = None; self.buscando = 0.; self.pasa = False; self.luz = textos.colores()["TENUE"]

    def abrir(self):
        """Abre el chat de tu Dot con el enlace propio de la app y espera su ventana sin congelar nada."""
        try:
            os.startfile("codex://dots")
        except OSError:
            self.avisar("No encuentro la app ChatGPT de Windows."); return
        if self.h is None:
            self.buscando = time.monotonic() + 30; self.raiz.after(500, self._buscar)

    def _buscar(self):
        if not self.buscando:
            return
        h = buscar()
        if h:
            self.buscando = 0.; self.montar(h)
        elif time.monotonic() > self.buscando:
            self.buscando = 0.; self.avisar("La app ChatGPT no llegó a abrirse. Prueba otra vez.")
        else:
            self.raiz.after(300, self._buscar)

    def montar(self, h):
        self.h = h; self.k = U.GetDpiForWindow(h) / 96; self.medida = self.donde = None; self.oculta = False; self.pasa = False; s = Sitio(ctypes.sizeof(Sitio)); U.GetWindowPlacement(h, ctypes.byref(s))
        self.v = {"h": h, "pid": pid_de(h), "ex": U.GetWindowLongW(h, -20), "s": s.s, "r": [s.r.left, s.r.top, s.r.right, s.r.bottom]}; ANTES.write_text(json.dumps(self.v), encoding="utf-8")
        r = self.r = tk.Toplevel(self.raiz); r.withdraw(); r.overrideredirect(True); r.title("BlueSalamanca - Chat"); r.attributes("-topmost", True); p = lambda n: round(n * self.k)
        self.l = tk.Label(r, text="●", font=("Segoe UI", 10)); self.l.pack(side="left", padx=(p(8), 0)); self.t = tk.Label(r, text=self.nombre(), font=("Segoe UI", 9, "bold"), cursor="fleur", anchor="w"); self.t.pack(side="left", fill="both", expand=True)
        for z in (self.t, self.l):
            z.bind("<Button-1>", self.coger); z.bind("<B1-Motion>", self.mover)
        bt = lambda x, o: tk.Button(r, text=x, command=o, relief="flat", bd=0, font=("Segoe UI", 9), padx=p(9), takefocus=0, cursor="hand2")
        self.b_x = bt("✕", self.cerrar); self.b_x.pack(side="right", fill="y"); self.b_pasa = bt("", lambda: self.traspasar(not self.pasa)); self.b_pasa.pack(side="right", fill="y")
        self.s = tk.Scale(r, from_=100, to=35, orient="horizontal", showvalue=0, highlightthickness=0, bd=0, relief="flat", sliderrelief="flat", length=p(80), width=p(8), sliderlength=p(14), command=self.opacar); self.s.pack(side="right", padx=p(8))
        self.l_tr = tk.Label(r, font=("Segoe UI", 8)); self.l_tr.pack(side="right"); self.vestir(); r.update_idletasks(); U.ShowWindow(h, 9); vx, vy, vw, vh = pantalla(); W, H = r.winfo_screenwidth(), r.winfo_screenheight(); a = self.aj
        an, al = max(p(ANCHO), a["ancho"]), max(p(ALTO), a["alto"]); x = max(0, W - an - p(340)) if a["x"] is None else max(vx, min(a["x"], vx + vw - 120)); y = H - al - 48 if a["y"] is None else max(vy - p(MENU - BARRA), min(a["y"], vy + vh - 120))
        U.SetWindowLongW(h, -20, U.GetWindowLongW(h, -20) | 0x80000); U.SetWindowPos(h, -1, x, y, an, al, QUIETO); self.s.set(a["opacidad"]); self.opacar(a["opacidad"]); self.colocar(); r.deiconify(); sin_foco(r); r.update_idletasks(); U.SetForegroundWindow(h)

    # --- aspecto ---------------------------------------------------------
    def colocar(self):
        """Recorta la barra de menus de la app y pone la nuestra en su sitio."""
        x, y, a, b = rect(self.h); m, n = round(MENU * self.k), round(BARRA * self.k)
        if (a, b) != self.medida:
            self.medida = (a, b); U.SetWindowRgn(self.h, G.CreateRectRgn(0, m, a, b), True)      # Windows se queda con la region
        self.r.geometry(f"{a}x{n}+{x}+{y + m - n}"); self.donde = (x, y, a, b)

    def opacar(self, v):
        self.aj["opacidad"] = int(float(v))
        if self.h:
            U.SetLayeredWindowAttributes(self.h, 0, round(255 * self.aj["opacidad"] / 100), 2)

    def traspasar(self, si):
        """Los clics pasan a lo que hay detras. La barra de arriba sigue respondiendo, para poder quitarlo."""
        self.pasa = si; traspasar(self.h, si); self.vestir()

    def vestir(self):
        """Colores y textos de la barra, segun el modo y el idioma."""
        f, t, s, a, d, c, m = TINTAS[textos.modo]; self.r.configure(bg=f); self.l.configure(bg=f, fg=self.luz); self.t.configure(bg=f, fg=t); self.l_tr.configure(bg=f, fg=s, text=T("Transparencia")); self.s.configure(bg=d, troughcolor=c, activebackground=textos.colores()["AZUL"])
        for b in (self.b_x, self.b_pasa):
            b.configure(bg=f, fg=t, activebackground=a, activeforeground=t)
        self.b_pasa.configure(text=T("Traspasando" if self.pasa else "Traspasar"), bg=m if self.pasa else f)

    def poner_luz(self, color):
        self.luz = color
        if self.r and str(self.l.cget("fg")) != color:
            self.l.configure(fg=color)

    def aplicar(self):
        if self.r:
            self.vestir(); self.t.configure(text=self.nombre()); self.s.set(self.aj["opacidad"])

    def coger(self, e):
        self.g = (e.x_root, e.y_root, *rect(self.h)[:2])

    def mover(self, e):
        x, y = self.g[2] + e.x_root - self.g[0], max(pantalla()[1] - round((MENU - BARRA) * self.k), self.g[3] + e.y_root - self.g[1]); U.SetWindowPos(self.h, None, x, y, 0, 0, 0x15); self.colocar()

    def tic(self):
        h = self.h
        if h is None:
            return
        if not U.IsWindow(h):                                    # se cerro la app
            self.cerrar(); return
        if U.IsIconic(h) or not U.IsWindowVisible(h) or U.IsZoomed(h):
            if U.IsZoomed(h) and not U.IsIconic(h):              # maximizada: se ve entera, con su propia barra
                U.SetWindowRgn(h, None, True); self.medida = None
            if not self.oculta:
                self.oculta = True; self.r.withdraw()
                if self.pasa:                                    # sin nuestra barra no habria como quitarlo
                    self.traspasar(False)
            return
        if self.oculta:
            self.oculta = False; self.medida = None; self.r.deiconify(); sin_foco(self.r); U.SetForegroundWindow(h)
        ex = U.GetWindowLongW(h, -20)
        if not ex & 0x80000:
            U.SetWindowLongW(h, -20, ex | 0x80000); self.opacar(self.aj["opacidad"])
        if bool(ex & 0x20) != self.pasa:
            traspasar(h, self.pasa)
        if not ex & 8:                                           # la app se quita sola de encima al abrir enlaces
            U.SetWindowPos(h, -1, 0, 0, 0, 0, NOMOVER)
        if self.medida is None or rect(h) != self.donde:
            self.colocar()

    def cerrar(self, minimizar=True):
        self.buscando = 0.; h, self.h = self.h, None
        if h is None:
            return
        if U.IsWindow(h) and not U.IsIconic(h) and not U.IsZoomed(h):
            self.aj.update(zip(("x", "y", "ancho", "alto"), rect(h)))
        devolver(self.v, minimizar); self.r.destroy(); self.r = None
