"""Detector de voz de Percepcion 0.1, con ayuda para canto o voz sobre musica.
Sin musica manda el detector original, tal cual. Si hay un fondo continuo, manda otro mas sensible que oye sin graves (bombo y bajo)."""
import collections, copy
import numpy as np
import sherpa_onnx as so

FS = 16000; UMBRAL = .3; CORTE = 140; N = 401; FONDO = .1      # FONDO: nivel minimo de los ultimos 3 s respecto al maximo; la voz sola tiene huecos
_n = np.arange(N) - N // 2
_h = -2 * CORTE / FS * np.sinc(2 * CORTE / FS * _n) * np.hamming(N); _h[N // 2] += 1
_h = _h.astype(np.float32); _Original = so.VoiceActivityDetector
Tramo = collections.namedtuple("Tramo", "start samples")


class Detector:
    def __init__(self, c, **k):
        self.normal = _Original(c, **k); c.silero_vad.threshold = UMBRAL; self.sensible = _Original(c, **k)
        self.cola = np.zeros(N - 1, np.float32); self.resto = np.zeros(0, np.float32); self.niveles = collections.deque(maxlen=30)
        self.salida = collections.deque(); self.hasta = 0; self.musica = False

    def accept_waveform(self, x):
        x = np.asarray(x, np.float32); self.normal.accept_waveform(x)
        y = np.concatenate([self.cola, x]); self.cola = y[-(N - 1):].copy(); self.sensible.accept_waveform(np.convolve(y, _h, "valid").astype(np.float32))
        self.resto = np.concatenate([self.resto, x])
        while len(self.resto) >= FS // 10:
            t, self.resto = self.resto[:FS // 10], self.resto[FS // 10:]; self.niveles.append(float(np.sqrt(np.mean(t * t))))
        self.musica = len(self.niveles) == 30 and min(self.niveles) > FONDO * max(self.niveles) and max(self.niveles) > .005
        for d, manda in ((self.normal, not self.musica), (self.sensible, self.musica)):
            while not d.empty():
                t = d.front; ini, m = t.start, np.array(t.samples, np.float32); d.pop()
                if manda and ini + len(m) - self.hasta > FS // 5:        # al cambiar de detector no se repite lo ya entregado
                    m = m[max(0, self.hasta - ini):]; ini = max(ini, self.hasta); self.salida.append(Tramo(ini, m)); self.hasta = ini + len(m)

    def is_speech_detected(self):
        return (self.sensible if self.musica else self.normal).is_speech_detected()

    def empty(self):
        return not self.salida

    @property
    def front(self):
        return self.salida[0]

    def pop(self):
        self.salida.popleft()

    def flush(self):
        self.normal.flush(); self.sensible.flush(); self.accept_waveform(np.zeros(1, np.float32))
