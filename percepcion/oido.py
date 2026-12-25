"""Proceso OIDO: recibe PCM del puente WASAPI por aplicacion y lo convierte en texto y sonidos. Sin red.
Doble pase: parcial en streaming (rapido) y frase definitiva (preciso). Salidas: 3 = la aplicacion o la captura termino."""
import argparse, collections, json, os, queue, struct, subprocess, sys, threading, time, wave
from pathlib import Path
import comun
from comun import emitir

CAB = struct.Struct("<4sIIIQQ")
FS, CANALES = 44100, 2                 # formato aprobado en Audio 0.2
FS16 = 16000
RAPIDO = "sherpa-onnx-streaming-zipformer-es-kroko-2025-08-06"
PRECISO = "sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8"
SONIDOS = "sherpa-onnx-zipformer-small-audio-tagging-2024-04-15"
IGNORAR = {"Speech", "Silence", "Narration, monologue", "Male speech, man speaking", "Female speech, woman speaking",
           "Conversation", "Speech synthesizer", "Inside, small room", "Child speech, kid speaking"}


def exacto(f, n):
    b = b""
    while len(b) < n:
        c = f.read(n - len(b))
        if not c:
            return None
        b += c
    return b


EN = set("the you my in that with what was when i of there are not fact and is it to for this have but they we were on as be".split())
ES = set("que de la el en y los las un una por con para es lo se no me mi su como pero más muy hay al del yo eso esto fue cuando qué porque".split())


class Idioma:
    """El modelo preciso es multilingue y a veces salta al ingles en medio de voz en espanol. Si lo reciente era espanol,
    un salto suelto se cambia por la version del modelo rapido (solo espanol). Tres seguidas en ingles = la voz cambio de verdad."""
    def __init__(self):
        self.es = 0; self.seguidas = 0

    def elegir(self, preciso, rapido):
        p = [x.strip(".,;:¿?¡!\"").lower() for x in preciso.split()]
        en, es = sum(x in EN for x in p), sum(x in ES for x in p)
        if en >= 2 and en > es:
            self.seguidas += 1
            if self.es >= 1 and self.seguidas < 3 and len(rapido.split()) >= 3:
                return rapido, True
        elif es:
            self.es += 1; self.seguidas = 0
        if self.seguidas >= 3:
            self.es = 0
        return preciso, False


class Remuestreo:
    """44.1 -> 16 kHz con filtro seno-ventana y estado entre bloques (441 entradas = 160 salidas exactas)."""
    P = 32

    def __init__(self, np):
        self.np = np; P = self.P
        pos = np.arange(160)[:, None] * 441 / 160 + P - np.arange(441 + 2 * P)[None, :]
        fc = 2 * 7400 / FS
        w = np.where(np.abs(pos) <= P, .5 + .5 * np.cos(np.pi * np.clip(pos / P, -1, 1)), 0)
        self.m = (fc * np.sinc(fc * pos) * w).astype(np.float32)
        self.m /= self.m.sum(1, keepdims=True)
        self.r = np.zeros(2 * P, np.float32)

    def __call__(self, x):
        np = self.np; self.r = np.concatenate([self.r, x]); k = (len(self.r) - 2 * self.P) // 441
        if k <= 0:
            return np.zeros(0, np.float32)
        v = np.lib.stride_tricks.sliding_window_view(self.r, 441 + 2 * self.P)[::441][:k]
        y = (v @ self.m.T).ravel(); self.r = self.r[k * 441:].copy()
        return y.astype(np.float32)


class Anillo:
    """Ultimos 30 s a 16 kHz mono, para frases y para enviar audio original a la IA."""
    def __init__(self, np, seg=30):
        self.np = np; self.n = seg * FS16; self.b = np.zeros(self.n, np.float32); self.total = 0; self.c = threading.Lock()

    def poner(self, x):
        with self.c:
            i = self.total % self.n; k = min(len(x), self.n - i)
            self.b[i:i + k] = x[:k]
            if k < len(x):
                self.b[:len(x) - k] = x[k:]
            self.total += len(x)

    def tomar(self, desde, hasta):
        with self.c:
            hasta = min(hasta, self.total); desde = max(0, desde, self.total - self.n)
            if hasta <= desde:
                return self.np.zeros(0, self.np.float32)
            return self.b[self.np.arange(desde, hasta) % self.n].copy()


def main():
    comun.utf8()
    p = argparse.ArgumentParser()
    p.add_argument("--fuente", required=True, help="comando del puente, en JSON")
    p.add_argument("--volcado", type=Path, help="solo pruebas: guarda el audio de 16 kHz recibido")
    p.add_argument("--sin-preciso", action="store_true")
    a = p.parse_args()
    import numpy as np, sherpa_onnx as so
    m = comun.MODELOS
    r = m / RAPIDO
    rapido = so.OnlineRecognizer.from_transducer(
        tokens=str(r / "tokens.txt"), encoder=str(r / "encoder.onnx"), decoder=str(r / "decoder.onnx"), joiner=str(r / "joiner.onnx"),
        num_threads=1, enable_endpoint_detection=False)
    vc = so.VadModelConfig(); vc.silero_vad.model = str(m / "silero_vad.onnx"); vc.sample_rate = FS16; vc.num_threads = 1
    vc.silero_vad.threshold = .5; vc.silero_vad.min_silence_duration = .45; vc.silero_vad.min_speech_duration = .2; vc.silero_vad.max_speech_duration = 9
    voz = so.VoiceActivityDetector(vc, buffer_size_in_seconds=40)
    preciso = None
    q = m / PRECISO
    if not a.sin_preciso and (q / "encoder.int8.onnx").exists():
        preciso = so.OfflineRecognizer.from_transducer(encoder=str(q / "encoder.int8.onnx"), decoder=str(q / "decoder.int8.onnx"),
                                                       joiner=str(q / "joiner.int8.onnx"), tokens=str(q / "tokens.txt"), num_threads=2, model_type="nemo_transducer")
        s = preciso.create_stream(); s.accept_waveform(FS16, np.zeros(FS16, np.float32)); preciso.decode_stream(s)
    etiquetas = None
    e = m / SONIDOS
    if (e / "model.int8.onnx").exists():
        etiquetas = so.AudioTagging(so.AudioTaggingConfig(model=so.AudioTaggingModelConfig(
            zipformer=so.OfflineZipformerAudioTaggingModelConfig(model=str(e / "model.int8.onnx")), num_threads=1),
            labels=str(e / "class_labels_indices.csv"), top_k=5))

    hijo = subprocess.Popen(json.loads(a.fuente), stdin=subprocess.PIPE, stdout=subprocess.PIPE, creationflags=comun.SIN_VENTANA)

    def cerrar():
        if volcado:
            volcado.close()
        try:
            hijo.stdin.close(); hijo.wait(2)
        except Exception:
            hijo.kill()                 # solo el puente que abrio este proceso
        os._exit(0)
    volcado = None
    pedidos = comun.vigilar_padre(cerrar)
    emitir("oido_listo", preciso=preciso is not None, sonidos=etiquetas is not None)

    paquetes = queue.Queue(maxsize=1000)
    cuenta = collections.Counter(); desfase = [None]; fin = threading.Event()

    def leer():
        while True:
            c = exacto(hijo.stdout, CAB.size)
            if c is None:
                break
            magia, n, flags, desc, qpc, ahora = CAB.unpack(c)
            if magia != b"BSA1" or n > FS:
                emitir("oido_error", detalle="flujo de audio invalido"); break
            pcm = exacto(hijo.stdout, n * 2 * CANALES)
            if pcm is None:
                break
            # QPC (100 ns) -> hora UTC: minimo desfase observado = llegada con menos espera en la tuberia
            d = time.time() - ahora / 1e7
            desfase[0] = d if desfase[0] is None else min(desfase[0], d)
            cuenta["paquetes"] += 1; cuenta["muestras"] += n; cuenta["descartados_puente"] = desc
            if flags & 1 and cuenta["paquetes"] > 1:
                cuenta["discontinuidades"] += 1
            if flags & 4:
                cuenta["errores_reloj"] += 1
            try:
                paquetes.put_nowait((pcm, n, qpc))
            except queue.Full:
                cuenta["descartados_oido"] += 1
        fin.set()
    threading.Thread(target=leer, daemon=True).start()

    anillo = Anillo(np); frases = queue.Queue(maxsize=20)

    def repasar():
        idioma = Idioma()
        while True:
            x, t_ini, t_fin, texto, n, musica = frases.get()
            if preciso is not None:
                s = preciso.create_stream(); s.accept_waveform(FS16, x); preciso.decode_stream(s)
                texto, cambiado = idioma.elegir(s.result.text.strip() or texto, texto)
                cuenta["saltos_de_idioma"] += cambiado
            if musica and len(texto.split()) < 3:
                continue                    # con musica, una palabra suelta suele ser un invento del modelo
            if texto:
                emitir("frase", n=n, texto=texto, t_ini=t_ini, t_fin=t_fin, preciso=preciso is not None, musica=musica)
    threading.Thread(target=repasar, daemon=True).start()

    def oir_sonidos():
        previo = None; quieto = 0
        while True:
            time.sleep(.5)
            total = anillo.total; x = anillo.tomar(total - 2 * FS16, total)
            if len(x) < FS16 or float(np.sqrt(np.mean(x * x))) < .003:
                quieto += 1
                if quieto > 4:
                    previo = None
                continue
            quieto = 0
            s = etiquetas.create_stream(); s.accept_waveform(FS16, x)
            todas = etiquetas.compute(s)
            minimo = .6 if any(v.name == "Speech" and v.prob > .4 for v in todas) else .35      # con voz encima, exigir mas
            mejores = [(v.name, round(float(v.prob), 2)) for v in todas if v.name not in IGNORAR and v.prob >= minimo]
            if mejores and mejores[0][0] != previo:
                previo = mejores[0][0]; emitir("sonido", nombre=previo, p=mejores[0][1])
    if etiquetas is not None:
        threading.Thread(target=oir_sonidos, daemon=True).start()

    flujo = rapido.create_stream(); previo = ""; n_frase = 1
    base = 0                            # muestras 16k consumidas antes del enunciado actual
    marcas = collections.deque(maxlen=4000)   # (muestra16k final, hora UTC de captura)
    t_audio = None; ultimo_paquete = time.time(); informe = time.time()
    remu = Remuestreo(np); volcado = None
    if a.volcado:
        volcado = wave.open(str(a.volcado), "wb"); volcado.setnchannels(1); volcado.setsampwidth(2); volcado.setframerate(FS16)
    TROZO = 8 * FS16; ultima_voz = 0; ultimo_trozo = 0; nivel = 0.; suena = None

    def hora(muestra):
        for fin_m, t in reversed(marcas):
            if fin_m <= muestra:
                return t + (muestra - fin_m) / FS16
        return marcas[0][1] if marcas else time.time()

    while True:
        while not pedidos.empty():
            o = pedidos.get()
            if o.get("op") == "clip":
                x = anillo.tomar(anillo.total - int(o["seg"] * FS16), anillo.total)
                ruta = Path(o["ruta"])
                if len(x) >= FS16 // 2 and float(np.abs(x).max()) > .002:
                    with wave.open(str(ruta), "wb") as w:
                        w.setnchannels(1); w.setsampwidth(2); w.setframerate(FS16); w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
                    emitir("clip", ruta=str(ruta), seg=round(len(x) / FS16, 2), id=o.get("id"))
                else:
                    emitir("clip", ruta=None, id=o.get("id"))
        x = None
        try:
            pcm, n, qpc = paquetes.get(timeout=.05)
            bloque = np.frombuffer(pcm, "<i2").reshape(-1, CANALES).astype(np.float32).mean(1) / 32768
            t_audio = qpc / 1e7 + desfase[0] + n / FS; ultimo_paquete = time.time()
            x = remu(bloque)
        except queue.Empty:
            if fin.is_set():
                if volcado:
                    volcado.close()
                codigo = hijo.wait(3); limite = time.time() + 2
                while not frases.empty() and time.time() < limite:
                    time.sleep(.05)
                emitir("oido_fin", codigo=codigo, **cuenta); return 3 if codigo in (0, 4) else 1
            if time.time() - ultimo_paquete > .3:      # sin paquetes = silencio: permite cerrar la frase
                x = np.zeros(FS16 // 20, np.float32); t_audio = time.time()
        if x is not None and len(x):
            if volcado:
                if anillo.total % (FS16 // 2) < len(x):
                    emitir("marca", muestra=anillo.total + len(x), t_captura=t_audio)
                volcado.writeframesraw((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
            anillo.poner(x); marcas.append((anillo.total, t_audio))
            flujo.accept_waveform(FS16, x)
            while rapido.is_ready(flujo):
                rapido.decode_stream(flujo)
            res = rapido.get_result_all(flujo); texto = res.text.strip()
            if texto and texto != previo:
                t_pal = hora(base + int((res.timestamps[-1] if res.timestamps else 0) * FS16))
                emitir("parcial", n=n_frase, texto=texto, t_palabra=t_pal); previo = texto
            voz.accept_waveform(x); nivel = max(nivel, float(np.abs(x).max()))
            if voz.is_speech_detected() or not voz.empty():
                ultima_voz = anillo.total
            # Canto o voz tapada por musica: el detector de voz no la marca; se intenta igual cada 8 s
            if preciso is not None and anillo.total - max(ultima_voz, ultimo_trozo) >= TROZO:
                ini = anillo.total - TROZO; ultimo_trozo = anillo.total; y = anillo.tomar(ini, anillo.total)
                if float(np.sqrt(np.mean(y * y))) > .008 and not frases.full():
                    frases.put_nowait((y, hora(ini), hora(anillo.total), "", n_frase, True)); n_frase += 1
            while not voz.empty():
                tramo = voz.front; ini = tramo.start; muestras = np.array(tramo.samples, np.float32); voz.pop()
                if texto:                              # vaciar la cola del modelo rapido para no perder la ultima palabra
                    flujo.accept_waveform(FS16, np.zeros(int(1.5 * FS16), np.float32))
                    while rapido.is_ready(flujo):
                        rapido.decode_stream(flujo)
                    texto = rapido.get_result(flujo).strip()
                try:
                    frases.put_nowait((muestras, hora(ini), hora(ini + len(muestras)), texto, n_frase, False)); n_frase += 1
                except queue.Full:
                    cuenta["frases_perdidas"] += 1
                flujo = rapido.create_stream(); previo = ""; base = anillo.total
        if time.time() - informe >= 5:
            informe = time.time(); emitir("oido_salud", cola=paquetes.qsize(), pico=round(nivel, 4), **cuenta)
            if (nivel > .002) != suena:
                suena = nivel > .002; emitir("oido_nivel", suena=suena)
            nivel = 0.


if __name__ == "__main__":
    raise SystemExit(main())
