"""Vision y sonido. Se carga solo cuando vas a compartir una ventana. Usa las carpetas percepcion y vision."""
import os, sys, threading
from pathlib import Path

AQUI = Path(__file__).resolve().parent
sys.path.insert(1, str(AQUI.parent / "percepcion"))
import comun, percibir
sys.path.insert(2, str(comun.VISION))
from PIL import Image, ImageTk
import sesion_activa as sa
from ventana import win_api
import captura

fuente_original = percibir.fuente_de


class Hijo(percibir.Hijo):
    """Igual que el original, pero arranca la vista ligera y el oido preparado de esta carpeta."""
    fuente = None

    def abrir(self):
        self.cmd = [str(AQUI / {"vista.py": "vista_ligera.py", "oido.py": "oido_listo.py"}[Path(x).name]) if Path(x).name in ("vista.py", "oido.py") else x for x in self.cmd]
        super().abrir()
        if self.fuente:                                          # reinicio en plena sesion: la misma aplicacion
            self.pedir({"fuente": self.fuente})

    def escuchar(self, fuente):
        self.fuente = fuente; return self.pedir({"fuente": fuente})


percibir.Hijo = Hijo


class Motor(percibir.Percepcion):
    """El principal de Percepcion 0.1; tiene el oido cargado antes de compartir. Con oir=False no carga nada de sonido."""
    suena = None; sin_fuente = False; reserva = None; acabando = False

    def __init__(self, a, decir, oir):
        self.oir = oir; super().__init__(a, decir=decir); self.oido_de = self.tomar_oido; self.preparar_oido()

    def preparar_oido(self):
        """Carga los modelos y espera. No captura nada: el puente de audio se abre en tomar_oido."""
        with self.c:
            if self.oir and self.reserva is None and not self.acabando:
                self.reserva = percibir.Hijo("oido", [sys.executable, "-B", str(AQUI / "oido_listo.py"), "--fuente", "[]"], self.q)

    def soltar_oido(self):
        with self.c:
            h, self.reserva = self.reserva, None
        if h:
            threading.Thread(target=h.cerrar, daemon=True).start()

    def tomar_oido(self, fuente):
        with self.c:
            h, self.reserva = self.reserva, None
            if h is None or h.estado in ("detenido", "fallo"):
                self.preparar_oido(); h, self.reserva = self.reserva, None
            h.escuchar(fuente); return h

    def _evento(self, origen, e):
        with self.c:                                             # el oido responde al instante: que ya este apuntado como hijo
            if e["ev"] == "oido_nivel":
                self.suena = e["suena"]
            elif e["ev"] == "vista_sesion":
                self.suena = None; self.sin_fuente = False
            super()._evento(origen, e)
        if e["ev"] == "vista_fin":
            self.preparar_oido()                                 # listo para la proxima ventana

    def cerrar(self):
        with self.c:
            self.acabando = True; h, self.reserva = self.reserva, None
        if h:
            h.cerrar()
        super().cerrar()
