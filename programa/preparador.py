"""BlueSalamanca Preparador 0.2. Pones un video (al lado del programa, arrastrandolo a la ventana o eligiendolo), se separa solo en clips,
eliges uno o marcas Inicio y Fin, y salen las laminas solo de esa parte."""
import sys
sys.dont_write_bytecode = True
import base64, ctypes, io, os, queue, threading, time, traceback
from ctypes import wintypes as w
from pathlib import Path
import tkinter as tk
from tkinter import filedialog, messagebox
import cv2
from PIL import Image, ImageTk
import laminas as L, automatico as A

AQUI = A.AQUI; GRABACIONES = Path.home() / "Videos"; BUZON = AQUI / "datos" / "abrir_video.txt"; TITULO = "BlueSalamanca · Láminas"; NOMBRE = os.environ.get("BSA_NOMBRE", "tu Dot")
FONDO, CAJA, TEXTO, TENUE, AZUL, VERDE, AMBAR = "#171c24", "#242d39", "#edf2f7", "#a7b4c5", "#2f5d8c", "#5fd38d", "#f2b84b"


class Soltar:
    """Arrastrar archivos desde el Explorador. El aviso de Windows solo apunta las rutas; la ventana las recoge despues."""
    def __init__(self, root):
        self.cola = queue.SimpleQueue(); U, S = ctypes.WinDLL("user32"), ctypes.WinDLL("shell32"); LR = ctypes.c_ssize_t
        P = ctypes.WINFUNCTYPE(LR, w.HWND, w.UINT, w.WPARAM, w.LPARAM); U.SetWindowLongPtrW.argtypes = [w.HWND, ctypes.c_int, ctypes.c_void_p]; U.SetWindowLongPtrW.restype = ctypes.c_void_p
        U.CallWindowProcW.argtypes = [ctypes.c_void_p, w.HWND, w.UINT, w.WPARAM, w.LPARAM]; U.CallWindowProcW.restype = LR; U.GetAncestor.argtypes = [w.HWND, w.UINT]; U.GetAncestor.restype = w.HWND
        S.DragAcceptFiles.argtypes = [w.HWND, w.BOOL]; S.DragQueryFileW.argtypes = [ctypes.c_void_p, w.UINT, w.LPWSTR, w.UINT]; S.DragFinish.argtypes = [ctypes.c_void_p]; viejos = {}

        def aviso(h, m, wp, lp):
            if m == 0x233:                                      # WM_DROPFILES
                for i in range(S.DragQueryFileW(wp, 0xFFFFFFFF, None, 0)):
                    b = ctypes.create_unicode_buffer(S.DragQueryFileW(wp, i, None, 0) + 1); S.DragQueryFileW(wp, i, b, len(b)); self.cola.put(b.value)
                S.DragFinish(wp); return 0
            return U.CallWindowProcW(viejos[h], h, m, wp, lp)
        self.cb = P(aviso); self.hwnd = U.GetAncestor(root.winfo_id(), 2)
        U.GetWindowLongPtrW.argtypes = [w.HWND, ctypes.c_int]; U.GetWindowLongPtrW.restype = ctypes.c_void_p
        viejos[self.hwnd] = U.GetWindowLongPtrW(self.hwnd, -4); U.SetWindowLongPtrW(self.hwnd, -4, ctypes.cast(self.cb, ctypes.c_void_p)); S.DragAcceptFiles(self.hwnd, True)


class App:
    def __init__(self, ruta=None, vigilar=None):
        r = self.root = tk.Tk(); r.withdraw(); r.title(TITULO); r.configure(bg=FONDO); r.resizable(False, False)
        self.k = max(1., r.winfo_fpixels("1i") / 96); self.W, self.H = self.px(640), self.px(360)
        self.play = None; self.v = None; self.rec = None; self.ult = "ini"; self.res = None; self.caja = (0, 0, self.W, self.H); self.p0 = None
        self.pide = None; self.hay = threading.Event(); self.salio = None
        self.tareas = []; self.actual = None; self.hilo = None; self.cancel = threading.Event(); self.fin_t = None; self.av = ("", 0.); self.t0 = 0.
        self.vigia = A.Vigia(vigilar or [AQUI, AQUI / "PONER VIDEOS AQUI"]); self.prox = 0.
        c = tk.Frame(r, bg=FONDO); c.pack(padx=self.px(14), pady=self.px(12)); f = tk.Frame(c, bg=FONDO); f.pack(fill="x")
        self.boton(f, "Elegir vídeo", self.elegir, AZUL).pack(side="left"); self.boton(f, "Última grabación de OBS", self.ultima).pack(side="left", padx=self.px(6))
        self.l_video = self.rot(f, "Arrastra un vídeo a esta ventana", TENUE); self.l_video.pack(side="left", padx=self.px(6))
        g = tk.Frame(c, bg=FONDO); g.pack(fill="x", pady=self.px(8)); iz = tk.Frame(g, bg=FONDO); iz.pack(side="left"); de = tk.Frame(g, bg=FONDO); de.pack(side="left", fill="both", expand=True, padx=(self.px(10), 0))
        self.cv = tk.Canvas(iz, width=self.W, height=self.H, bg="#0e1218", highlightthickness=0, cursor="crosshair"); self.cv.pack()
        self.cv.bind("<ButtonPress-1>", self.r0); self.cv.bind("<B1-Motion>", self.r1); self.cv.bind("<ButtonRelease-1>", self.r2)
        self.rot(de, "1. Toca un clip", TEXTO).pack(fill="x"); q = tk.Frame(de, bg=CAJA); q.pack(fill="both", expand=True, pady=self.px(4)); barra = tk.Scrollbar(q); barra.pack(side="right", fill="y")
        self.li = tk.Canvas(q, width=self.px(214), bg=CAJA, highlightthickness=0, yscrollcommand=barra.set, cursor="hand2"); self.li.pack(side="left", fill="both", expand=True); barra.configure(command=self.li.yview); self.clips = []; self.sel = None; self.minis = []
        self.li.bind("<Button-1>", lambda e: self.elegir_clip(int(self.li.canvasy(e.y) // self.alto()))); self.li.bind("<MouseWheel>", lambda e: self.li.yview_scroll(-e.delta // 120, "units"))
        self.l_est = self.rot(c, "", TEXTO, font=("Segoe UI", 12, "bold")); self.l_est.pack(fill="x"); self.barra = tk.Canvas(c, height=self.px(6), bg=CAJA, highlightthickness=0); self.barra.pack(fill="x", pady=(self.px(4), self.px(10)))
        self.s = {}; self.l_t = {}
        for q, n in (("ini", "Inicio"), ("fin", "Fin")):
            f = tk.Frame(c, bg=FONDO); f.pack(fill="x", pady=(0, self.px(5))); self.rot(f, n, TEXTO, width=6).pack(side="left"); self.boton(f, "◀", lambda q=q: self.paso(q, -1)).pack(side="left")
            self.s[q] = tk.Scale(f, from_=0, to=1, orient="horizontal", showvalue=False, command=lambda x, q=q: self.mover(q), bg="#5b6d84", troughcolor=CAJA, highlightthickness=0, bd=0, sliderrelief="flat", width=self.px(16)); self.s[q].pack(side="left", fill="x", expand=True, padx=self.px(6))
            self.boton(f, "▶", lambda q=q: self.paso(q, 1)).pack(side="left"); self.l_t[q] = self.rot(f, "0.000 s", TEXTO, width=10); self.l_t[q].pack(side="left", padx=(self.px(8), 0))
        self.rot(c, "Opcional: afina con Inicio y Fin, o arrastra un marco sobre la imagen para quedarte solo con lo que te interesa.", TENUE).pack(fill="x")
        f = tk.Frame(c, bg=FONDO); f.pack(fill="x", pady=(self.px(6), 0)); self.b_play = self.boton(f, "Ver el tramo", self.jugar); self.b_play.pack(side="left", padx=(0, self.px(6))); self.det = tk.StringVar(value=list(A.DETALLE)[0]); o = tk.OptionMenu(f, self.det, *A.DETALLE, command=lambda _: self.botones()); o.configure(bg=CAJA, fg=TEXTO, activebackground="#394b60", activeforeground=TEXTO, relief="flat", bd=0, highlightthickness=0, font=("Segoe UI", 10)); o["menu"].configure(bg=CAJA, fg=TEXTO); o.pack(side="left")
        self.b_rec = self.boton(f, "Quitar recorte", self.sin_recorte); self.b_rec.pack(side="left", padx=self.px(6)); self.b_hacer = self.boton(f, "2. Sacar láminas", self.hacer, AZUL); self.b_hacer.pack(side="left", fill="x", expand=True)
        f = tk.Frame(c, bg=FONDO); f.pack(fill="x", pady=(self.px(6), 0)); self.b_copiar = self.boton(f, "Copiar pedido otra vez", self.copiar); self.b_copiar.pack(side="left"); self.b_carp = self.boton(f, "Abrir carpeta", lambda: os.startfile(self.res["carpeta"])); self.b_carp.pack(side="left", padx=self.px(6)); self.b_todo = self.boton(f, "Hacer todo el vídeo", self.hacer_todo); self.b_todo.pack(side="right")
        r.protocol("WM_DELETE_WINDOW", self.cerrar); r.report_callback_exception = lambda *e: messagebox.showerror("Preparador", "".join(traceback.format_exception(*e))[-900:])
        threading.Thread(target=self.lector, daemon=True).start(); self.estado("Pon un vídeo en la carpeta del programa o arrástralo aquí."); self.botones(); r.update_idletasks(); self.soltar = Soltar(r); r.deiconify()
        if ruta:
            self.poner([ruta])
        self.tic()

    def px(self, n):
        return round(n * self.k)

    def boton(self, p, t, f, fondo=CAJA):
        return tk.Button(p, text=t, command=f, bg=fondo, fg=TEXTO, activebackground="#394b60", activeforeground=TEXTO, disabledforeground="#66748a", font=("Segoe UI", 10), relief="flat", bd=0, padx=self.px(10), pady=self.px(6), cursor="hand2")

    def rot(self, p, t, color, font=("Segoe UI", 10), **k):
        return tk.Label(p, text=t, bg=FONDO, fg=color, font=font, anchor="w", justify="left", **k)

    def estado(self, t, color=TEXTO):
        self.l_est.configure(text=t, fg=color)

    # --- entrada de videos ---
    def poner(self, rutas):
        """Cada video se abre y se separa en clips. Con varios a la vez, queda a la vista el ultimo."""
        malos = 0; lista = []
        for x in rutas:
            x = Path(x); lista += sorted(y for y in x.iterdir() if y.suffix.lower() in A.TIPOS) if x.is_dir() else [x]
        for x in lista:
            if x.suffix.lower() not in A.TIPOS:
                malos += 1; continue
            if not any(t["f"] == x and t["q"] == "separar" for t in self.tareas + ([self.actual] if self.actual else [])):
                self.tareas.append({"q": "separar", "f": x})
        if malos and not self.actual and not self.tareas:
            self.estado("Eso no es un vídeo. Sirven MP4, MKV, MOV, WEBM, AVI y FLV.", AMBAR)

    def ultima(self):
        try:
            v = [x for x in GRABACIONES.iterdir() if x.suffix.lower() in A.TIPOS]
        except OSError:
            v = []
        self.poner([max(v, key=lambda x: x.stat().st_mtime)]) if v else self.estado(f"No hay vídeos en {GRABACIONES}.", AMBAR)

    def elegir(self):
        self.poner(filedialog.askopenfilenames(initialdir=str(GRABACIONES), title="Elige uno o varios vídeos", filetypes=[("Vídeos", " ".join("*" + t for t in sorted(A.TIPOS))), ("Todos", "*.*")]))

    def abrir(self, f):
        """Muestra el video. Lanza ValueError si no se puede leer."""
        v = L.Video(f); n, fps, dur = v.n, v.fps, v.dur; v.cerrar(); self.v = {"ruta": Path(f), "n": n, "fps": fps}; self.rec = None; self.res = None; self.play = None; self.poner_clips([])
        for q in self.s:
            self.s[q].configure(to=n - 1)
        self.s["ini"].set(0); self.s["fin"].set(n - 1); m = Path(f).name; self.l_video.configure(text=f"{m[:60]}{'…' if len(m) > 60 else ''}  ·  {dur:.1f} s  ·  {fps:.0f} por segundo", fg=TEXTO); self.ver("ini")

    # --- vista previa ---
    def lector(self):
        """Lee cuadros aparte. Con self.play = (video, inicio, fin) los pasa en bucle a su velocidad real, saltando los que no lleguen a tiempo."""
        v = None; j = None; t0 = 0.; n = 0
        while True:
            p = self.play
            if p is None:
                j = None; self.hay.wait(); self.hay.clear(); p = self.play
            try:
                quiero = p[0] if p else self.pide[0]
                if v is None or v.ruta != quiero:
                    if v:
                        v.cerrar()
                    v = None; v = L.Video(quiero); j = None
                if p:
                    if p is not j or n > p[2]:
                        j = p; n = p[1]; v.ir(n); t0 = time.monotonic()
                    toca = p[1] + int((time.monotonic() - t0) * v.fps)
                    if n > toca:
                        time.sleep(min(.05, (n - toca) / v.fps)); continue
                    while n < toca and n <= p[2]:
                        v.c.grab(); n += 1
                    marca = (p[0], n)
                else:
                    marca = self.pide; v.ir(marca[1])
                ok, im = v.c.read(); n += 1
                if ok:
                    k = min(self.W / im.shape[1], self.H / im.shape[0]); im = cv2.resize(im, (max(1, round(im.shape[1] * k)), max(1, round(im.shape[0] * k))), interpolation=cv2.INTER_LINEAR if p else cv2.INTER_AREA); self.salio = (marca, Image.fromarray(cv2.cvtColor(im, cv2.COLOR_BGR2RGB)), p is not None)
                elif p:
                    n = p[2] + 1
            except (ValueError, TypeError):
                v = None; time.sleep(.05)

    def jugar(self):
        if self.play:
            self.play = None; self.ver("ini")
        elif self.v:
            self.play = (self.v["ruta"], int(self.s["ini"].get()), int(self.s["fin"].get())); self.hay.set(); self.botones()

    def ver(self, q):
        self.ult = q; self.play = None; self.pide = (self.v["ruta"], int(self.s[q].get())); self.hay.set(); self.botones()

    def mover(self, q):
        if self.v:
            a, b = int(self.s["ini"].get()), int(self.s["fin"].get())
            if a >= b:
                self.s["fin"].set(min(self.v["n"] - 1, a + 1)) if q == "ini" else self.s["ini"].set(max(0, b - 1))
                if int(self.s["ini"].get()) >= int(self.s["fin"].get()):
                    self.s["ini"].set(int(self.s["fin"].get()) - 1) if q == "ini" else self.s["fin"].set(int(self.s["ini"].get()) + 1)
            if self.play is None or (int(self.s["ini"].get()), int(self.s["fin"].get())) != self.play[1:]:      # el eco de poner las barras no corta la reproduccion
                self.sel = None; self.pintar_sel(); self.ver(q)

    def paso(self, q, d):
        if self.v:
            self.s[q].set(int(self.s[q].get()) + d); self.mover(q)

    def frac(self, e):
        x, y, a, h = self.caja; return min(1, max(0, (e.x - x) / a)), min(1, max(0, (e.y - y) / h))

    def r0(self, e):
        self.p0 = self.frac(e) if self.v else None

    def r1(self, e):
        if self.p0:
            a, b = self.p0, self.frac(e); self.rec = (min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1])); self.marco()

    def r2(self, _):
        if self.rec and (self.rec[2] - self.rec[0] < .05 or self.rec[3] - self.rec[1] < .05):
            self.rec = None                                     # un clic suelto no es un recorte
        self.marco(); self.botones()

    def sin_recorte(self):
        self.rec = None; self.marco(); self.botones()

    def marco(self):
        self.cv.delete("rec")
        if self.rec:
            x, y, a, h = self.caja; b = self.rec; self.cv.create_rectangle(x + b[0] * a, y + b[1] * h, x + b[2] * a, y + b[3] * h, outline=AMBAR, width=self.px(2), tags="rec")

    # --- trabajo ---
    def tramo(self):
        """Primer y ultimo cuadro elegidos."""
        return int(self.s["ini"].get()), int(self.s["fin"].get())

    def botones(self):
        si = lambda x: "normal" if x else "disabled"; libre = self.v and not self.actual; t = "2. Sacar láminas"
        if self.v:
            a, b = self.tramo(); f = self.v["fps"]; n, k = A.cuantas((b - a + 1) / f, f, A.DETALLE[self.det.get()]); t = f"2. Sacar láminas de {f'clip {self.sel + 1:02d}' if self.sel is not None else 'este tramo'}: {(b - a + 1) / f:.1f} s, hasta {k} lámina{'s' if k > 1 else ''}"
            for q, x in (("ini", a), ("fin", b)):
                self.l_t[q].configure(text=f"{x / f:.3f} s")
        self.b_hacer.configure(text="Cancelar" if self.actual else t, state=si(self.v or self.actual)); self.b_rec.configure(state=si(self.rec)); self.b_todo.configure(state=si(libre)); self.b_play.configure(text="Parar" if self.play else "Ver el tramo", state=si(self.v))
        self.b_carp.configure(state=si(self.res)); self.b_copiar.configure(state=si(self.res))

    def hacer(self):
        if self.actual:
            self.cancel.set(); self.tareas.clear(); return
        a, b = self.tramo(); f = self.v["fps"]; self.tareas.append({"q": "laminas", "f": self.v["ruta"], "tramo": (round(a / f, 4), round(b / f, 4)), "rec": self.rec, "det": A.DETALLE[self.det.get()]})

    def hacer_todo(self):
        self.tareas.append({"q": "laminas", "f": self.v["ruta"], "tramo": None, "rec": self.rec, "det": A.DETALLE[self.det.get()]})

    def empezar(self):
        t = self.tareas.pop(0)
        if t["q"] == "separar":
            try:
                self.abrir(t["f"])
            except (ValueError, OSError) as e:
                self.estado(str(e), AMBAR); return
        self.actual = t; self.cancel.clear(); self.fin_t = None; self.av = ("Empezando", 0.); self.t0 = time.time(); av = lambda x, p: setattr(self, "av", (x, p))

        def ir():
            try:
                self.fin_t = ("ok", A.separar(t["f"], av, self.cancel.is_set) if t["q"] == "separar" else A.procesar(t["f"], t["tramo"], t["rec"], t["det"], av, self.cancel.is_set))
            except ValueError as e:
                self.fin_t = ("mal", str(e))
            except Exception as e:
                self.fin_t = ("mal", f"Falló: {type(e).__name__}: {e}"[:200])
        self.hilo = threading.Thread(target=ir, daemon=True); self.hilo.start(); self.botones()

    def acabar(self):
        q, x = self.fin_t; t = self.actual; self.actual = None; self.fin_t = None; self.barra.delete("all")
        if q == "mal":
            self.estado(x, AMBAR)
        elif x is None:
            self.estado("Cancelado. Puedes marcar Inicio y Fin a mano.")
        elif t["q"] == "separar":
            self.poner_clips(x); n = sum(not c["quieto"] for c in x); self.estado(f"{n} clip{'s' if n != 1 else ''}. Toca el que quieras y pulsa Sacar láminas.", VERDE)
        else:
            self.res = x; n = sum(c["laminas"] for c in x["clips"]); self.estado(("Ya estaba hecho" if x["ya"] else f"Listo en {time.time() - self.t0:.0f} s") + f": {n} lámina{'s' if n > 1 else ''}. {self.al_portapapeles()}", VERDE)
        self.botones()

    # --- clips ---
    def alto(self):
        return self.px(134)

    def poner_clips(self, clips):
        self.clips = clips; self.sel = None; self.minis = []; self.li.delete("all"); h = self.alto(); m = self.px(8)
        for i, c in enumerate(clips):
            y = i * h; self.li.create_rectangle(0, y, self.px(214), y + h - 2, fill=CAJA, width=0, tags=f"f{i}")
            if c["mini"]:
                im = Image.open(io.BytesIO(base64.b64decode(c["mini"]))); im = im.resize((round(im.width * self.k), round(im.height * self.k))) if self.k != 1 else im; f = ImageTk.PhotoImage(im); self.minis.append(f); self.li.create_image(self.px(107), y + self.px(4), image=f, anchor="n")
            self.li.create_text(m, y + self.px(114), text=f"{c['id']:02d}   {c['ini']:.1f} – {c['fin']:.1f} s" + ("   casi quieto" if c["quieto"] else ""), fill=TENUE if c["quieto"] else TEXTO, anchor="nw", font=("Segoe UI", 9))
        self.li.configure(scrollregion=(0, 0, self.px(214), len(clips) * h), yscrollincrement=h // 3); self.li.yview_moveto(0)

    def pintar_sel(self):
        for i in range(len(self.clips)):
            self.li.itemconfigure(f"f{i}", fill=AZUL if i == self.sel else CAJA)

    def elegir_clip(self, i):
        """Lo marca y lo reproduce en bucle."""
        if 0 <= i < len(self.clips):
            c = self.clips[i]; self.sel = i; self.play = (self.v["ruta"], c["a"], c["b"]); self.s["ini"].set(c["a"]); self.s["fin"].set(c["b"]); self.pintar_sel(); self.hay.set(); self.botones()

    # --- resultado ---
    def al_portapapeles(self):
        x = self.res
        try:
            A.copiar(A.pedido(x["carpeta"], x["clips"], x["guias"])); return f"Pedido copiado: pégalo en el chat de {NOMBRE} con Ctrl + V."
        except OSError:
            return "No pude copiar el pedido: pulsa Copiar pedido otra vez."

    def copiar(self):
        self.estado(self.al_portapapeles(), VERDE)

    def tic(self):
        while not self.soltar.cola.empty():
            self.poner([self.soltar.cola.get()])
        if time.monotonic() > self.prox:
            self.prox = time.monotonic() + .7; self.poner(self.vigia.nuevos())
            if BUZON.exists():
                try:
                    t = BUZON.read_text(encoding="utf-8"); BUZON.unlink(); self.root.deiconify(); self.root.lift(); self.root.focus_force(); self.poner([t] if t else [])
                except OSError:
                    pass
        s, self.salio = self.salio, None
        if s and self.v and s[0][0] == self.v["ruta"] and s[2] == bool(self.play):
            self.img = ImageTk.PhotoImage(s[1]); a, h = s[1].size; self.caja = ((self.W - a) // 2, (self.H - h) // 2, a, h); self.cv.delete("all"); self.cv.create_image(self.caja[0], self.caja[1], image=self.img, anchor="nw")
            self.cv.create_text(self.caja[0] + self.px(8), self.caja[1] + self.px(8), text=f"{s[0][1] / self.v['fps']:.2f} s" if s[2] else {"ini": "INICIO", "fin": "FIN"}[self.ult], fill=AMBAR, anchor="nw", font=("Segoe UI", 11, "bold")); self.marco()
        if self.actual:
            self.estado(f"{self.av[0]}... {self.av[1] * 100:.0f} %" + (f"   (después, {len(self.tareas)} más)" if self.tareas else "")); self.barra.delete("all"); self.barra.create_rectangle(0, 0, self.barra.winfo_width() * self.av[1], self.px(6), fill=VERDE, width=0)
            if self.fin_t:
                self.acabar()
        elif self.tareas:
            self.empezar()
        self.root.after(15 if self.play else 40, self.tic)

    def cerrar(self):
        self.cancel.set()
        if self.hilo:
            self.hilo.join(6)
        self.root.destroy()


def main():
    import msvcrt
    ruta = sys.argv[1] if len(sys.argv) > 1 and sys.argv[1] else ""; candado = open(AQUI / "datos" / "laminas_abierto", "w")
    try:
        msvcrt.locking(candado.fileno(), msvcrt.LK_NBLCK, 1)
    except OSError:                                             # ya hay una ventana: se le pasa el video
        BUZON.write_text(ruta, encoding="utf-8"); return
    BUZON.unlink(missing_ok=True)
    try:
        ctypes.windll.user32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
    except (AttributeError, OSError):
        pass
    App(ruta or None).root.mainloop()


if __name__ == "__main__":
    try:
        main()
    except Exception:
        messagebox.showerror("Preparador", traceback.format_exc()[-900:])
    os._exit(0)
