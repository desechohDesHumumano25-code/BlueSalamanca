"""OIDO de Percepcion 0.1 sin cambiarlo, preparado de antemano: carga los modelos al abrir la ventana y espera quieto.
Hasta que compartes una ventana no existe ninguna captura: el puente de audio se abre cuando la ventana manda la orden."""
import sys
from pathlib import Path
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "percepcion"))
import json, os, threading
import grifo_padre
import comun, oido
import sherpa_onnx, voz_musica

_Popen = oido.subprocess.Popen


class Pronto:
    """Un modelo que se carga en su propio hilo. Quien lo usa espera solo si todavia no esta."""
    todos = []

    def __init__(self, crear):
        self._v = self._e = None

        def ir():
            try:
                self._v = crear()
            except Exception as e:
                self._e = e
        self._h = threading.Thread(target=ir, daemon=True); self._h.start(); Pronto.todos.append(self)

    def _esperar(self):
        self._h.join()
        if self._e:
            raise self._e
        return self._v

    def __getattr__(self, n):
        return getattr(self._esperar(), n)


def a_la_vez(clase, nombre):
    f = getattr(clase, nombre); setattr(clase, nombre, staticmethod(lambda *a, **k: Pronto(lambda: f(*a, **k))))


class Proceso:
    """subprocess visto por oido.py: antes de abrir el puente, espera la orden por la entrada estandar."""
    PIPE = oido.subprocess.PIPE

    @staticmethod
    def Popen(_, **k):
        for x in Pronto.todos:
            x._esperar()                          # si un modelo falla, se sabe aqui y no a media frase
        comun.emitir("oido_preparado")
        for linea in sys.stdin:
            try:
                f = json.loads(linea).get("fuente")
            except (ValueError, AttributeError):
                continue
            if f:
                return _Popen(json.loads(f), **k)
        os._exit(0)                               # se cerro la ventana sin compartir


for _c in (sherpa_onnx.OnlineRecognizer, sherpa_onnx.OfflineRecognizer):
    a_la_vez(_c, "from_transducer")
oido.subprocess = Proceso; sherpa_onnx.VoiceActivityDetector = voz_musica.Detector
if __name__ == "__main__":
    raise SystemExit(oido.main())
