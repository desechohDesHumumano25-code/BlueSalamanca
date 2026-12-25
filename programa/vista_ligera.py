"""VISTA de Percepcion 0.1 sin cambiarla, gastando menos: las imagenes siguen igual, pero el texto de la pantalla se lee solo de vez en cuando.
Leer texto era lo que mas procesador usaba, y en directo el Dot recibe imagenes, no ese texto."""
import sys
from pathlib import Path
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "percepcion"))
import os, threading, time
os.environ.setdefault("OMP_NUM_THREADS", "1")
import grifo_padre
import vista

ultimo = [None, 0.]; usado = [0.]                 # cuadro mas nuevo y su hora; hora del que se leyo


class Lectura(vista.Lectura):
    def __init__(self):
        super().__init__(hilos=1); self.libre = 0.

    def procesar(self, bgr):
        """Descansa nueve veces lo que tardo la lectura anterior, y despues lee el cuadro mas nuevo, no el que esperaba."""
        time.sleep(max(0., self.libre - time.monotonic()))
        img, usado[0] = (ultimo[0], ultimo[1]) if ultimo[0] is not None else (bgr, time.time())
        t = time.monotonic(); r = super().procesar(img); d = time.monotonic() - t; self.libre = time.monotonic() + min(40., max(1., 9 * d)); return r


class Escenas(vista.Escenas):
    def poner(self, img, t):
        ultimo[:] = [img, t]; super().poner(img, t)


def emitir(ev, _emitir=vista.emitir, **c):
    if ev == "pantalla" and usado[0]:
        c["t_captura"] = usado[0]
    _emitir(ev, **c)


vista.Lectura, vista.Escenas, vista.emitir = Lectura, Escenas, emitir
if __name__ == "__main__":
    raise SystemExit(vista.main())
