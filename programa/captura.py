"""Compartir UNA ventana elegida, con las piezas aprobadas de Vision 0.2.3 (Selection, Announcement, Session, Latest, Pendiente,
codificar, NativeStop) sin modificarlas. Lo unico nuevo: pausa al cambiar de pestana y permiso del sonido."""
import collections, ctypes, inspect, re, shutil, threading, time
from pathlib import Path, PureWindowsPath

import cv2
from windows_capture import WindowsCapture
import sesion_activa as sa
from codificar import codificar
from laboratorio import Latest, NativeStop, Session
from pendiente import Pendiente
from seleccion import Selection, start_native

NAVEGADORES = {"chrome.exe", "msedge.exe", "brave.exe", "firefox.exe", "opera.exe", "opera_gx.exe", "vivaldi.exe", "chromium.exe",
               "arc.exe", "zen.exe", "librewolf.exe", "waterfox.exe"}
DEMORA = .4      # s. En navegadores cada cuadro espera esto: si en ese tiempo cambia la pestana, no sale
if "window_hwnd" not in inspect.signature(WindowsCapture).parameters:
    raise RuntimeError("windows-capture sin ventana exacta")


def es_navegador(ident):
    return PureWindowsPath(ident.image).name.casefold() in NAVEGADORES


def limpio(titulo):
    """'(3) Video - YouTube' y 'Video - YouTube' son la misma pestana; Edge ademas anade 'y 2 paginas mas'."""
    t = re.sub(r"^\W*\(\d+\+?\)\s*", "", titulo)
    return re.sub(r"\s+(?:y|and)\s+\d+\s+(?:páginas?\s+más|more\s+pages?)", "", t).strip().casefold()


def ventanas(U, probe, titulo):
    """Solo las ventanas que Vision 0.2.3 considera elegibles. [(Identity, titulo)]"""
    from ctypes import wintypes as w
    r = []; P = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)

    def ver(h, _):
        i = probe(h)
        if i:
            r.append((i, titulo(h)))
        return True
    cb = P(ver); U.EnumWindows.argtypes = [P, w.LPARAM]; U.EnumWindows(cb, 0)
    return r


class Compartida:
    def __init__(self, inst, probe, titulo, ident, titulo_elegido, permiso, silencio, vigilar_pestana, anotar):
        self.titulo, self.permiso, self.silencio, self.vigilar_pestana, self.anotar = titulo, permiso, silencio, vigilar_pestana, anotar
        self.puerta = Selection(probe)
        if self.puerta.choose(ident.hwnd) != ident or limpio(titulo(ident.hwnd)) != limpio(titulo_elegido):
            raise ValueError("Esa ventana cambió. Vuelve a elegirla.")
        self.ident = ident; self.navegador = es_navegador(ident); self.nombre = titulo_elegido
        self.permitidos = {limpio(titulo_elegido)}
        self.pausa = None                 # titulo de la pestana no autorizada, si estamos en pausa
        self.vista = None; self.n = 0     # ultimo cuadro publicado, para la miniatura
        self.motivo = None; self.fin = threading.Event(); self.terminada = threading.Event(); self.sin_cierre = False
        self._c = threading.Lock(); self._nativo = {}; self._listo = threading.Event(); self._oido = None
        self.puerta.start(None)           # hasta que la persona detenga
        self.anuncio = sa.Announcement(inst, self.puerta); self.carpeta = self.anuncio.folder
        self.cache = Latest(); self.cache.source = "WGC selected HWND; callback arrival"
        self.sesion = Session(self.carpeta, self.cache); self.pend = Pendiente()
        self._permiso_oido()
        threading.Thread(target=self._capturar, daemon=True).start()
        threading.Thread(target=self._publicar, daemon=True).start()

    def permitir_actual(self):
        if self.pausa:
            self.nombre = self.pausa; self.permitidos.add(limpio(self.pausa))

    def _permiso_oido(self):
        v = "0" if self.silencio.is_set() or self.pausa else "1"
        if v != self._oido:
            try:
                self.permiso.write_text(v, encoding="ascii"); self._oido = v
            except OSError:
                pass

    def _capturar(self):
        try:
            cap = WindowsCapture(cursor_capture=False, draw_border=None, secondary_window=None, minimum_update_interval=None,
                                 window_hwnd=self.ident.hwnd)

            @cap.event
            def on_frame_arrived(frame, control):
                if not self.puerta.allowed():
                    self.detener("La ventana se cerró o se minimizó"); return
                self.pend.poner(frame.frame_buffer.copy(), time.monotonic())

            @cap.event
            def on_closed():
                self.detener("La ventana se cerró")
            start_native(self.puerta, cap, self._nativo, self.fin.is_set, lambda m: self.detener("No se pudo iniciar"))
        except Exception as e:
            self.anotar(f"captura: {type(e).__name__}: {e}"); self.detener("Windows no dejó capturar esa ventana")
        finally:
            self._listo.set()

    def _autorizada(self):
        """Mira el titulo: si es un navegador y cambio la pestana, no."""
        if not self.navegador or not self.vigilar_pestana.is_set():
            self.pausa = None; return True
        t = self.titulo(self.ident.hwnd)
        self.pausa = None if limpio(t) in self.permitidos else (t or "sin título")
        return self.pausa is None

    def _publicar(self):
        """Mismo orden que ventana.publish de Vision 0.2.3, con la espera de pestana en medio."""
        demora = DEMORA if self.navegador else 0.
        seq = 0; latido = 0.; reciente = None; nuevo = False; desde = time.monotonic() - demora; espera = collections.deque()
        motivo = "La ventana se cerró o se minimizó"
        while not self.fin.is_set() and self.puerta.allowed():
            ahora = time.monotonic()
            try:
                if ahora - latido >= .5:
                    if not self.anuncio.renew():
                        break
                    latido = ahora
                it = self.pend.tomar(ahora)
                if it is not None:
                    reciente = it; nuevo = True
                if self._autorizada():
                    if desde is None:
                        desde = ahora; nuevo = True
                    if nuevo and reciente is not None and ahora - desde >= demora:
                        espera.append((reciente, ahora)); nuevo = False
                    while espera and ahora - espera[0][1] >= demora:
                        (img, at), _ = espera.popleft()
                        self.cache.offer(codificar(cv2, img), received_at=at)
                        h, w = img.shape[:2]; k = min(1., 640 / max(w, h))
                        self.vista = cv2.cvtColor(cv2.resize(img, None, fx=k, fy=k, interpolation=cv2.INTER_AREA), cv2.COLOR_BGRA2RGB); self.n += 1
                else:
                    desde = None; espera.clear()
                self._permiso_oido()
                par = self.cache.get(86400)
                if par and par[1]["seq"] != seq:
                    if not self.sesion.publish(par):
                        break
                    seq = par[1]["seq"]
            except PermissionError:       # otro proceso lo esta leyendo: se reintenta
                pass
            except Exception as e:
                self.anotar(f"publicar: {type(e).__name__}: {e}"); motivo = "Error al leer la ventana"; break
            time.sleep(.05)
        self.detener(motivo)

    def detener(self, motivo):
        """Corta al instante y termina en segundo plano. Se puede llamar varias veces."""
        with self._c:
            if self.fin.is_set():
                return
            self.motivo = motivo; self.fin.set()
        self.puerta.revoke(); self.vista = None
        threading.Thread(target=self._cerrar, daemon=True).start()

    def _cerrar(self):
        import percibir
        percibir.borrar(self.permiso)     # sin permiso, el grifo cierra el sonido
        for f in (self.anuncio.revoke, self.sesion.stop):
            try:
                f()
            except Exception as e:
                self.anotar(f"cierre: {type(e).__name__}: {e}")
        self._listo.wait(3); c = self._nativo.get("control")
        if c is not None:
            z = NativeStop(c, 3.); z.start(); self.sin_cierre = not z.confirmed.wait(3.2)
        elif not self._listo.is_set():
            self.sin_cierre = True
        percibir.borrar(self.permiso)
        time.sleep(.3); shutil.rmtree(self.carpeta, ignore_errors=True)
        self.terminada.set()
