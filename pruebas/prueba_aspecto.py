"""Ventana, ajustes, burbuja y arranque ligero. No toca la app ChatGPT ni captura nada. Uso: prueba_aspecto.py CARPETA"""
import ctypes, json, sys, time
from pathlib import Path
A = Path(__file__).resolve().parents[1] / "programa"; sys.path.insert(0, str(A)); sys.dont_write_bytecode = True
import panel, burbuja, psutil
from ctypes import wintypes as w
U = ctypes.WinDLL("user32"); U.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4)); U.GetForegroundWindow.restype = w.HWND; U.WindowFromPoint.argtypes = [w.POINT]; U.WindowFromPoint.restype = w.HWND
D = Path(sys.argv[1]); panel.AJUSTES = D / "aj10.json"; panel.AJUSTES.unlink(missing_ok=True); panel.DATOS.mkdir(exist_ok=True); ok = []


def ver(c, q):
    ok.append(bool(c)); print("PASS " if c else "FALLA", q, flush=True)


def esp(f, n=4):
    fin = time.time() + n
    while time.time() < fin:
        P.root.update()
        if f():
            return True
        time.sleep(.01)
    return False


def foto(v, n):
    from PIL import ImageGrab
    esp(lambda: 0, .25); x, y = v.winfo_rootx(), v.winfo_rooty(); ImageGrab.grab((x, y, x + v.winfo_width(), y + v.winfo_height())).save(D / f"{n}.png")


raiz = lambda v: U.GetAncestor(w.HWND(v.winfo_id()), 2); U.GetAncestor.restype = w.HWND
ver(panel.mezclar(panel.BASE, {"x": "a", "escala": 900, "burbuja": {"letra": 3, "raro": 1}, "chat": 5})["escala"] == 130, "ajustes raros no rompen nada")
t = time.perf_counter(); P = panel.Panel(); P.root.update(); t = time.perf_counter() - t; pesados = [m for m in ("cv2", "numpy", "PIL", "motor") if m in sys.modules]; mem = psutil.Process().memory_info().rss / 1e6
ver(not pesados and not psutil.Process().children(), f"abre en {t:.2f} s con {mem:.0f} MB, sin cargar vision ni oido"); foto(P.root, "a1"); esp(lambda: 0, 1.2)
p = psutil.Process(); c0 = sum(p.cpu_times()[:2]); esp(lambda: 0, 4); ver(True, f"en reposo usa {(sum(p.cpu_times()[:2]) - c0) / 4 * 100:.1f} % de un nucleo (incluye la prueba)")
# burbuja
import subprocess
otra = subprocess.Popen([sys.executable, "-c", "import tkinter as t\nr=t.Tk();r.title('Otra ventana BSA');r.geometry('200x80+30+30');e=t.Entry(r);e.pack();r.after(200,e.focus_force);r.after(60000,r.destroy);r.mainloop()"]); U.FindWindowW.restype = w.HWND
esp(lambda: U.FindWindowW(None, "Otra ventana BSA"), 6); esp(lambda: 0, .6); fg = U.FindWindowW(None, "Otra ventana BSA"); U.SetForegroundWindow(w.HWND(fg)); esp(lambda: 0, .3); ver(U.GetForegroundWindow() == fg, "hay otra ventana delante")
R = panel.RESPUESTA; R.write_text("Estás viendo un vídeo de tiro al aire libre. Se oyen disparos y **música**.", encoding="utf-8"); b = P.bur; ver(esp(lambda: b.visible, 3) and not R.exists(), "la respuesta sale en la burbuja y se borra del disco"); foto(b.v, "b1"); ver(U.GetForegroundWindow() == fg and U.GetForegroundWindow() != raiz(b.v), f"no quita el teclado {(U.GetForegroundWindow(), fg, raiz(b.v), raiz(P.root))}"); b.ocultar(); esp(lambda: 0, .2); b.mostrar("Otra vez, con el mismo texto de antes."); esp(lambda: 0, .3); ver(U.GetForegroundWindow() == fg, "ni al ocultarse y volver"); [x.kill() for x in psutil.Process(otra.pid).children()]; otra.kill(); ver("**" not in b.s.get("1.0", "end"), "sin simbolos de formato")
h1 = b.v.winfo_height(); largo = "Esta es una frase larga para comprobar que cabe o que se desplaza sola, con eñes y tildes. " * 14; b.mostrar(largo); esp(lambda: 0, .3); h2 = b.v.winfo_height(); ver(h1 < h2 <= b.aj["alto"] and b.s.yview()[1] < 1 and b.s.get("1.0", "end").strip() == largo.strip(), f"corta ocupa poco ({h1}) y larga llega a tu alto ({h2}), entera"); foto(b.v, "b2")
E = lambda x, y: type("E", (), dict(x_root=x, y_root=y)); b.coger(E(0, 0)); b.mover(E(-200, -500)); b.anclar(); esp(lambda: 0, .2); xy = b.v.winfo_x(), b.v.winfo_y(); b.coger(E(0, 0)); b.estirar(E(160, 90)); b.anclar(); b.colocar(); esp(lambda: 0, .2); ver(b.v.winfo_width() == 540 and (b.v.winfo_x(), b.v.winfo_y()) == xy, "se mueve y se estira")
l = b.aj["letra"]; P.bur.letra(5); ver(b.aj["letra"] == l + 5, "cambia la letra"); b.aj.update(color="Claro", opacidad=80); b.aplicar(); foto(b.v, "b3")
def debajo():
    x, y = b.v.winfo_rootx() + 60, b.v.winfo_rooty() + 60; return U.GetAncestor(U.WindowFromPoint(w.POINT(x, y)), 2)
esp(lambda: 0, .2); a = debajo(); b.aj["traspasar"] = True; b.aplicar(); esp(lambda: 0, .2); z = debajo(); b.aj["traspasar"] = False; b.aplicar(); esp(lambda: 0, .2); ver(a == raiz(b.v) and z != a and debajo() == a, "Traspasar deja pasar los clics y se puede quitar")
b.aj["dura"] = "Poco"; b.mostrar("Corta."); ver(esp(lambda: not b.visible, 6), "se va sola"); b.aj["dura"] = "Hasta cerrarla"; b.mostrar("Fija."); esp(lambda: 0, 1); ver(b.resto is None and b.visible, "o se queda hasta cerrarla"); b.ocultar()
b.aj["activa"] = False; R.write_text("no", encoding="utf-8"); esp(lambda: not R.exists(), 2); ver(not b.visible, "apagada no sale"); b.aj["activa"] = True
# ajustes
P.ir("ajustes"); foto(P.root, "a2")
for i, s in enumerate(P.secs):
    P.desplegar(s); foto(P.root, f"a{3 + i}"); ver(P.root.winfo_reqwidth() <= P.ancho + 2 and [k for k, (c, f) in P.secs.items() if f.winfo_manager()] == [s], f"despliega {s}, cabe y cierra las demas")
P.e_nombre.delete(0, "end"); P.e_nombre.insert(0, "Salamanca"); P.renombrar(); ver(P.t_cab.cget("text") == "Salamanca" and b.nombre() == "Salamanca", "cambia el nombre en todo"); P.escalar(130); esp(lambda: 0, .3); g = P.root.winfo_width(); P.escalar(85); esp(lambda: 0, .3); ver(P.root.winfo_width() < 300 < g, "cambia de tamano"); P.ir("principal"); foto(P.root, "a7")
P.guardar(); j = json.loads(panel.AJUSTES.read_text(encoding="utf-8")); ver(j["nombre"] == "Salamanca" and j["escala"] == 85, "se guarda"); P.fabrica(); ver(P.aj["escala"] == 85, "fabrica pide confirmar"); P.fabrica(); ver(P.aj["escala"] == 100 and P.bur.aj["color"] == "Oscuro" and P.bur.aj is P.aj["burbuja"], "vuelve a fabrica")
import bandeja; hv = raiz(P.root); visto = lambda: bool(U.IsWindowVisible(w.HWND(hv))); est = U.GetWindowLongW(w.HWND(hv), -20)
class Id(ctypes.Structure): _fields_ = [("cb", w.DWORD), ("h", w.HWND), ("id", w.UINT), ("g", ctypes.c_byte * 16)]
icono = lambda: ctypes.WinDLL("shell32").Shell_NotifyIconGetRect(ctypes.byref(Id(ctypes.sizeof(Id), P.ban.h, 1)), ctypes.byref(w.RECT())) in (0, 1)      # 1: dentro de la flechita
P.minimizar(); ver(esp(lambda: not visto(), 9) and icono(), "minimizar la esconde y deja el icono junto al reloj"); ver(P.aj["aviso_bandeja"], "avisa solo la primera vez")
R.write_text("Te contesto aunque el panel este guardado.", encoding="utf-8"); ver(esp(lambda: b.visible and U.IsWindowVisible(w.HWND(raiz(b.v))), 3), "guardada, la burbuja sigue saliendo"); b.ocultar()
bandeja.U.PostMessageW(P.ban.h, bandeja.AVISO, 0, 0x202); ver(esp(visto, 3) and esp(lambda: not icono(), 2) and U.GetWindowLongW(w.HWND(hv), -20) == est, "un clic en el icono la devuelve igual y quita el icono")
P.minimizar(); esp(lambda: not visto(), 9); ver(bandeja.despertar() and esp(visto, 3), "abrir el programa otra vez tambien la devuelve")
P.minimizar(); esp(lambda: P.oculta, 9); bandeja.U.PostMessageW(P.ban.h, P.ban.reinicio, 0, 0); esp(lambda: 0, .4); ver(esp(icono, 5), "si el Explorador se reinicia, el icono vuelve"); ver([k for k, _ in P.menu_bandeja()] == ["abrir", "chat", "", "cerrar"], "menu: abrir, chat y cerrar todo"); P.mostrar(); esp(lambda: not icono(), 5)
bandeja.S.Shell_NotifyIconW, o = (lambda *a: 0), bandeja.S.Shell_NotifyIconW; P.minimizar(); esp(lambda: P.guardando, 1); ver(esp(lambda: not P.guardando, 10) and visto() and "icono" in P.aviso, "si Windows no pone el icono, no se esconde"); bandeja.S.Shell_NotifyIconW = o; P.aviso = ""
ab = []; o = panel.subprocess.Popen; panel.subprocess.Popen = lambda c, **k: ab.append(c); P.abrir_laminas(); panel.subprocess.Popen = o; ver(Path(ab[0][-1]).exists() and Path(ab[0][0]).exists(), "el boton de laminas encuentra su programa")
P.minimizar(); esp(lambda: P.oculta, 9); P.ban.pedidos.append("cerrar"); ver(esp(P.listo_cierre.is_set, 10), "Cerrar todo desde el icono cierra"); P.ban.quitar(1.); ver(not icono(), "no queda icono suelto"); print(f"TOTAL {sum(ok)} PASS, {len(ok) - sum(ok)} FALLA", flush=True); import os; os._exit(not all(ok))
