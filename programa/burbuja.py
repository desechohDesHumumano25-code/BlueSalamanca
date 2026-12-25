"""Burbuja: lo que contesta tu Dot, encima de todo. Se arrastra, se estira y se cierra; no quita el teclado.
Tu Dot deja su respuesta en un archivo; se borra del disco al leerla. No lee el chat ni usa la red."""
import ctypes, os, re, time
from ctypes import wintypes as w
from pathlib import Path
import tkinter as tk

COLORES = {"Oscuro": ("#171c24", "#edf2f7", "#a7b4c5"), "Claro": ("#f6f8fa", "#16202b", "#5b6b7d"), "Azul": ("#14385f", "#ffffff", "#b9d6f5"), "Contraste": ("#000000", "#ffe94a", "#cfcfcf")}
DURA = {"Poco": .6, "Normal": 1., "Mucho": 2., "Hasta cerrarla": None}
TOPE = 40000                                                    # bytes por respuesta
U = ctypes.WinDLL("user32"); U.GetAncestor.argtypes = [w.HWND, w.UINT]; U.GetAncestor.restype = w.HWND; U.GetWindowLongW.argtypes = [w.HWND, ctypes.c_int]; U.GetWindowLongW.restype = ctypes.c_long; U.SetWindowLongW.argtypes = [w.HWND, ctypes.c_int, ctypes.c_long]; U.SetLayeredWindowAttributes.argtypes = [w.HWND, w.DWORD, ctypes.c_ubyte, w.DWORD]


def sin_foco(v):
    """Ventana que no toma el teclado ni sale en la barra de tareas."""
    h = U.GetAncestor(v.winfo_id(), 2); U.SetWindowLongW(h, -20, U.GetWindowLongW(h, -20) | 0x08000080)


def traspasar(h, si):
    """Con esto puesto, los clics pasan a lo que haya detras (la ventana tiene que ser translucida para Windows)."""
    e = U.GetWindowLongW(h, -20); n = e | 0x80020 if si else e & ~0x20
    if n != e:
        U.SetWindowLongW(h, -20, n)
        if si and not e & 0x80000:                               # recien translucida: sin esto no se veria
            U.SetLayeredWindowAttributes(h, 0, 255, 2)


def pantalla():
    m = U.GetSystemMetrics; return m(76), m(77), m(78), m(79)      # todos los monitores juntos


def leer(b):
    """Acepta como guarde Windows el archivo: UTF-8, UTF-16 o ANSI."""
    if b[:2] in (b"\xff\xfe", b"\xfe\xff"):
        return b.decode("utf-16", "replace")
    try:
        return b.decode("utf-8-sig")
    except UnicodeDecodeError:
        return b.decode("cp1252", "replace")


def limpio(t):
    t = re.sub(r"\*\*|__|`|^#+\s*", "", t.replace("\r\n", "\n"), flags=re.M); t = "".join(c for c in t if c == "\n" or ord(c) >= 32 and not 127 <= ord(c) < 160 and not 0xd800 <= ord(c) <= 0xdfff)
    return re.sub(r"\n{3,}", "\n\n", t).strip()


class Burbuja:
    def __init__(self, raiz, aj, archivo, nombre):
        self.raiz, self.aj, self.archivo, self.nombre = raiz, aj, Path(archivo), nombre; self.ultima = ""; self.visible = False; self.n = 0; self.resto = None; self.antes = 0.
        self.archivo.parent.mkdir(parents=True, exist_ok=True); self.archivo.unlink(missing_ok=True)      # una respuesta de otro dia no se muestra
        v = self.v = tk.Toplevel(raiz); v.withdraw(); v.overrideredirect(True); v.title("BlueSalamanca - Burbuja"); v.attributes("-topmost", True); self.k = v.winfo_fpixels("1i") / 96
        self.f = tk.Frame(v, bd=0); self.f.pack(fill="both", expand=True, padx=1, pady=1); self.c = tk.Frame(self.f, bd=0); self.c.pack(fill="x")
        self.t = tk.Label(self.c, font=("Segoe UI", 9, "bold"), anchor="w", cursor="fleur"); self.t.pack(side="left", fill="x", expand=True, padx=(self.px(10), 0)); self.b = []
        for x, o in (("✕", self.ocultar), ("A+", lambda: self.letra(1)), ("A−", lambda: self.letra(-1))):
            b = tk.Button(self.c, text=x, command=o, relief="flat", bd=0, font=("Segoe UI", 9), padx=self.px(7), pady=self.px(2), takefocus=0, cursor="hand2"); b.pack(side="right"); self.b.append(b)
        self.s = tk.Text(self.f, wrap="word", bd=0, relief="flat", highlightthickness=0, padx=self.px(10), pady=self.px(4), state="disabled", cursor="fleur", takefocus=0, height=1, width=1); self.s.pack(fill="both", expand=True); self.metro = tk.Label(self.f, justify="left", bd=0, padx=0, pady=0)      # nunca se ve: mide el alto del texto
        self.g = tk.Label(self.f, text="◢", font=("Segoe UI", 7), cursor="size_nw_se", bd=0, padx=0, pady=0); self.g.place(relx=1, rely=1, anchor="se")
        for z in (self.t, self.s):
            z.bind("<Button-1>", self.coger); z.bind("<B1-Motion>", self.mover); z.bind("<ButtonRelease-1>", lambda _: self.anclar())
        self.s.bind("<Double-Button-1>", lambda _: "break"); self.s.bind("<MouseWheel>", self.rueda); self.g.bind("<Button-1>", self.coger); self.g.bind("<B1-Motion>", self.estirar); self.g.bind("<ButtonRelease-1>", lambda _: (self.anclar(), self.colocar()))
        v.update_idletasks(); sin_foco(v); self.aplicar()

    def px(self, n):
        return round(n * self.k)

    # --- aspecto ---------------------------------------------------------
    def aplicar(self):
        """Pone al momento lo que diga Ajustes."""
        f, t, s = COLORES.get(self.aj["color"], COLORES["Oscuro"]); self.v.configure(bg=s)
        for z in (self.f, self.c):
            z.configure(bg=f)
        self.t.configure(bg=f, fg=s, text=self.nombre()); self.g.configure(bg=f, fg=s); self.s.configure(bg=f, fg=t, selectbackground=f, selectforeground=t, font=("Segoe UI", self.aj["letra"]))
        for b in self.b:
            b.configure(bg=f, fg=s, activebackground=s, activeforeground=f)
        self.v.attributes("-alpha", self.aj["opacidad"] / 100); traspasar(U.GetAncestor(self.v.winfo_id(), 2), self.aj["traspasar"])
        if self.visible:
            self.colocar()

    def letra(self, d):
        self.aj["letra"] = max(8, min(32, self.aj["letra"] + d)); self.aplicar()

    def colocar(self):
        """Ancho y alto maximo, los tuyos; si la respuesta es corta, ocupa menos."""
        vx, vy, vw, vh = pantalla(); a = self.aj; an = max(self.px(180), min(a["ancho"], vw)); W, H = self.v.winfo_screenwidth(), self.v.winfo_screenheight()
        if a["x"] is None or a["y"] is None:
            a["x"], a["y"], a["abajo"] = (W - an) // 2, H - self.px(90), True
        self.metro.configure(text=self.s.get("1.0", "end-1c"), font=("Segoe UI", a["letra"]), wraplength=an - self.px(24)); q = self.metro.winfo_reqheight()
        al = max(self.px(56), min(a["alto"], q + self.c.winfo_reqheight() + self.px(14))); x = max(vx, min(a["x"], vx + vw - an)); y = max(vy, min(a["y"] - al if a["abajo"] else a["y"], vy + vh - al)); self.v.geometry(f"{an}x{al}+{x}+{y}"); self.v.update_idletasks()

    def coger(self, e):
        self.q = (e.x_root, e.y_root, self.v.winfo_x(), self.v.winfo_y(), self.v.winfo_width(), self.v.winfo_height()); return "break"

    def mover(self, e):
        self.v.geometry(f"+{self.q[2] + e.x_root - self.q[0]}+{self.q[3] + e.y_root - self.q[1]}"); return "break"

    def estirar(self, e):
        self.aj["ancho"], self.aj["alto"] = max(self.px(180), self.q[4] + e.x_root - self.q[0]), max(self.px(70), self.q[5] + e.y_root - self.q[1]); self.v.geometry(f"{self.aj['ancho']}x{self.aj['alto']}")

    def anclar(self):
        """En la mitad de abajo de la pantalla crece hacia arriba; en la de arriba, hacia abajo."""
        self.v.update_idletasks(); y, h = self.v.winfo_y(), self.v.winfo_height(); self.aj["abajo"] = y + h / 2 > self.v.winfo_screenheight() / 2; self.aj["x"], self.aj["y"] = self.v.winfo_x(), y + h if self.aj["abajo"] else y

    def rueda(self, e):
        self.sola = False; self.s.yview_scroll(-e.delta // 120 * 2, "units"); return "break"

    # --- contenido -------------------------------------------------------
    def mostrar(self, t):
        t = limpio(t)
        if not t:
            return
        self.ultima = t; self.n += 1; f = DURA.get(self.aj["dura"], 1.); self.total = self.resto = None if f is None else max(5., 2.5 + len(t) / 14) * f; self.sola = True; self.antes = time.monotonic()
        self.s.configure(state="normal"); self.s.delete("1.0", "end"); self.s.insert("1.0", t); self.s.configure(state="disabled"); self.s.yview_moveto(0); self.t.configure(text=self.nombre()); self.colocar()
        if not self.visible:
            self.visible = True; self.v.deiconify(); sin_foco(self.v); traspasar(U.GetAncestor(self.v.winfo_id(), 2), self.aj["traspasar"])

    def ocultar(self):
        self.visible = False; self.v.withdraw()

    def recibir(self):
        try:
            s = self.archivo.stat()
            if not s.st_size or time.time() - s.st_mtime < .15:  # todavia se esta escribiendo
                return
            b = self.archivo.read_bytes()[:TOPE]; self.archivo.unlink()
        except OSError:
            return
        if self.aj["activa"]:
            self.mostrar(leer(b))

    def tic(self):
        self.recibir(); ya = time.monotonic(); d, self.antes = ya - self.antes, ya
        if not self.visible or self.resto is None:
            return
        x, y = self.v.winfo_pointerxy(); x -= self.v.winfo_x(); y -= self.v.winfo_y()
        if not self.aj["traspasar"] and 0 <= x < self.v.winfo_width() and 0 <= y < self.v.winfo_height():      # con el raton encima no se va
            return
        self.resto -= d; a, b = self.s.yview()
        if self.sola and b - a < .999:                           # si no cabe, baja sola al ritmo de lectura
            self.s.yview_moveto(max(0., min(1., (1 - self.resto / self.total - .15) / .7)) * (1 - (b - a)))
        if self.resto <= 0:
            self.ocultar()
