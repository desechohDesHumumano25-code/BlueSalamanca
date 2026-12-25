"""Proceso VISTA: lee la sesion ya autorizada de Vision 0.2.3 (sin modificarla) y convierte pantalla en texto.
Solo procesa la zona que cambio. Nunca captura por su cuenta ni cambia de sesion. Salidas: 3 = STOP/sesion terminada."""
import argparse, base64, json, os, sys, threading, time
from pathlib import Path
import comun
from comun import emitir

NUCLEO = 24          # diferencia minima de gris para considerar cambio
MIN_AREA = 40        # ignora cursor parpadeante
MAX_LINEAS = 200


def zonas(cv2, np, antes, ahora):
    """Rectangulos cambiados, agrupando horizontalmente para no cortar palabras."""
    if antes is None or antes.shape != ahora.shape:
        return [(0, 0, ahora.shape[1], ahora.shape[0])], True
    m = cv2.threshold(cv2.absdiff(antes, ahora), NUCLEO, 255, cv2.THRESH_BINARY)[1]
    if cv2.countNonZero(m) < MIN_AREA:
        return [], False
    m = cv2.dilate(m, np.ones((13, 61), np.uint8))
    h, w = ahora.shape
    n, _, st, _ = cv2.connectedComponentsWithStats(m)
    cajas = [tuple(int(v) for v in st[i][:4]) for i in range(1, n)]
    if len(cajas) > 6 or sum(a * b for _, _, a, b in cajas) > .6 * w * h:
        x0 = min(c[0] for c in cajas); y0 = min(c[1] for c in cajas)
        x1 = max(c[0] + c[2] for c in cajas); y1 = max(c[1] + c[3] for c in cajas)
        cajas = [(x0, y0, x1 - x0, y1 - y0)]
    return cajas, False


def cruza(a, b):
    return a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]


def ampliar(zona, lineas, w, h, margen=10):
    """Incluye completas las lineas ya conocidas que toca la zona, para no releer media palabra."""
    x0, y0 = max(0, zona[0] - margen), max(0, zona[1] - margen)
    x1, y1 = min(w, zona[0] + zona[2] + margen), min(h, zona[1] + zona[3] + margen)
    cambio = True
    while cambio:
        cambio = False
        for c, _ in lineas:
            if cruza((x0, y0, x1 - x0, y1 - y0), c):
                n = (min(x0, c[0]), min(y0, c[1]), max(x1, c[0] + c[2]), max(y1, c[1] + c[3]))
                if n != (x0, y0, x1, y1):
                    x0, y0, x1, y1 = n; cambio = True
    return x0, y0, x1 - x0, y1 - y0


class Lectura:
    """OCR local incremental. lineas = [((x,y,w,h), texto)]"""
    def __init__(self, hilos=2):
        import cv2, numpy as np
        from rapidocr import RapidOCR
        self.cv2, self.np = cv2, np
        self.ocr = RapidOCR(params={"Global.log_level": "error", "Global.use_cls": False,
                                    "Det.limit_type": "max", "Det.limit_side_len": 1280,
                                    "EngineConfig.onnxruntime.intra_op_num_threads": hilos})
        self.gris = None; self.lineas = []
        self.ocr(np.full((64, 320, 3), 255, np.uint8))      # calentar

    def procesar(self, bgr):
        gris = self.cv2.cvtColor(bgr, self.cv2.COLOR_BGR2GRAY)
        cajas, completo = zonas(self.cv2, self.np, self.gris, gris)
        self.gris = gris
        if completo:
            self.lineas = []
        nuevos, h, w = [], *gris.shape
        for z in cajas:
            x, y, a, b = ampliar(z, self.lineas, w, h)
            viejas = [l for l in self.lineas if cruza((x, y, a, b), l[0])]
            self.lineas = [l for l in self.lineas if l not in viejas]
            r = self.ocr(bgr[y:y + b, x:x + a].copy())
            for caja, texto, p in zip(r.boxes if r.boxes is not None else [], r.txts or [], r.scores or []):
                if p < .5 or not texto.strip():
                    continue
                xs, ys = caja[:, 0], caja[:, 1]
                c = (int(xs.min()) + x, int(ys.min()) + y, int(xs.max() - xs.min()), int(ys.max() - ys.min()))
                self.lineas.append((c, texto.strip()[:300]))
                if texto.strip() not in [v[1] for v in viejas]:
                    nuevos.append(texto.strip()[:300])
        self.lineas = sorted(self.lineas, key=lambda l: (l[0][1] // 12, l[0][0]))[:MAX_LINEAS]
        return nuevos, len(cajas), completo


class Escenas:
    """Ultimo minuto en imagenes: guarda un cuadro por cambio de escena y arma UNA lamina. Solo en memoria hasta escribirla."""
    VENTANA, MAX = 60., 12

    def __init__(self, cv2, np, carpeta):
        import collections
        self.cv2, self.np, self.d = cv2, np, carpeta; self.l = collections.deque(); self.prev = None; self.escrita = 0.; self.sucia = False; self.n = 0

    def poner(self, img, t):
        cv2, np = self.cv2, self.np
        m = cv2.resize(img, (48, 27), interpolation=cv2.INTER_AREA).astype(np.int16)
        ult = self.l[-1][0] if self.l else 0
        nueva = self.prev is None or (np.abs(m - self.prev).mean() > 14 and t - ult >= 1.5) or t - ult > 6
        h, w = img.shape[:2]; k = min(480 / w, 300 / h); c = np.zeros((324, 480, 3), np.uint8); r = cv2.resize(img, (max(1, int(w * k)), max(1, int(h * k))), interpolation=cv2.INTER_AREA)
        c[24:24 + r.shape[0], (480 - r.shape[1]) // 2:(480 - r.shape[1]) // 2 + r.shape[1]] = r
        if nueva:
            self.n += 1; self.l.append((t, c, self.n)); self.prev = m; self.sucia = True
        self.actual = (t, c, self.n + 1)
        while self.l and (t - self.l[0][0] > self.VENTANA or len(self.l) > self.MAX - 1):
            self.l.popleft()
        ahora = time.time()
        if (self.sucia and ahora - self.escrita > .8) or ahora - self.escrita > 2:
            self.escribir(ahora)

    def escribir(self, ahora):
        cv2, np = self.cv2, self.np; filas = []; tiempos = []
        for t, c, n in list(self.l) + [self.actual]:      # numero fijo por escena: texto e imagen nunca se desfasan
            c = c.copy(); fin = n == self.actual[2]
            cv2.putText(c, f"E{n}  {time.strftime('%H:%M:%S', time.localtime(t))}" + ("  AHORA" if fin else ""), (6, 18), 0, .6, (255, 255, 255), 1, cv2.LINE_AA)
            filas.append(c); tiempos.append([round(t, 2), n])
        while len(filas) % 3:
            filas.append(np.zeros((324, 480, 3), np.uint8))
        jpg = cv2.imencode(".jpg", np.vstack([np.hstack(filas[i:i + 3]) for i in range(0, len(filas), 3)]), [cv2.IMWRITE_JPEG_QUALITY, 85])[1]
        tmp = self.d / "ahora.jpg.tmp"; tmp.write_bytes(jpg.tobytes())
        try:
            os.replace(tmp, self.d / "ahora.jpg")
        except PermissionError:          # el Dot la esta leyendo: se intenta en el proximo cuadro
            return
        self.escrita = ahora; self.sucia = False; emitir("lamina", escenas=tiempos)


def main():
    comun.utf8()
    p = argparse.ArgumentParser()
    p.add_argument("--raiz", type=Path, default=comun.VISION)
    p.add_argument("--cuadro", type=Path, required=True, help="donde dejar el ultimo cuadro para la IA")
    p.add_argument("--sesion", help="solo esta sesion (tras reinicio)")
    p.add_argument("--volcado", type=Path, help="solo pruebas: guarda cada cuadro leido")
    p.add_argument("--vivo", type=Path, help="carpeta donde mantener la lamina del ultimo minuto")
    p.add_argument("--prueba", action="store_true", help="laboratorio sintetico, no Windows")
    a = p.parse_args()
    sys.path.insert(0, str(comun.VISION))
    import sesion_activa as sa          # modulo aprobado, sin cambios
    import lector
    if a.prueba:
        nacer = sa.process_birth if sys.platform == "win32" else lambda pid: int(Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[19])
        verificar = lambda t: True
    else:
        if sys.platform != "win32":
            emitir("vista_error", detalle="Windows requerido"); return 2
        from ventana import win_api
        _, sonda, _ = win_api([None])
        nacer = sa.process_birth

        def verificar(t):
            i = sonda(t[0]); return i is not None and sa.identity_tuple(i) == t
        lector.limited = sa.shared_windows
    import faulthandler
    faulthandler.dump_traceback_later(45)      # si la carga se cuelga, deja escrito donde
    lec = Lectura()
    faulthandler.cancel_dump_traceback_later()
    # Despues de cargar las bibliotecas: en Windows, un hilo leyendo stdin bloquea la carga de DLL como OpenCV
    def salir():                         # si cierran la ventana de golpe, tampoco quedan imagenes en disco
        if a.vivo:
            time.sleep(.3)
            for n in ("ahora.jpg", "ahora.jpg.tmp", "ahora.txt", "ahora.tmp"):
                try:
                    (a.vivo / n).unlink(missing_ok=True)
                except OSError:
                    pass
        os._exit(0)
    comun.vigilar_padre(salir)
    cv2, np = lec.cv2, lec.np
    emitir("vista_lista")
    sesion, ultimo, saltados, leidos = a.sesion, 0, 0, 0
    escenas = Escenas(cv2, np, a.vivo) if a.vivo else None; pid_visto = None
    while sesion is None:                # espera a que la persona pulse Compartir en el panel aprobado
        try:
            v = sa.verify_pointer(a.raiz, verificar, nacer)[0]; sesion = v["id"]; pid_visto = v["target"][1]
        except lector.Stopped:
            time.sleep(.3)
    emitir("vista_sesion", sesion=sesion, pid=pid_visto)
    turno = threading.Condition(); pendiente = [None]

    def leer_texto():                    # siempre el cuadro mas nuevo; nunca acumula atraso
        while True:
            with turno:
                while pendiente[0] is None:
                    turno.wait()
                img, seq, t_cap, t_leido, leidos, saltados = pendiente[0]; pendiente[0] = None
            nuevos, n, completo = lec.procesar(img)
            emitir("pantalla", seq=seq, t_captura=t_cap, t_leido=t_leido, zonas=n, completo=completo,
                   nuevos=nuevos, lineas=[x[1] for x in lec.lineas], leidos=leidos, saltados=saltados)
    threading.Thread(target=leer_texto, daemon=True).start()
    while True:
        try:
            v, carpeta = sa.verify_pointer(a.raiz, verificar, nacer)
            if v["id"] != sesion:
                raise lector.Stopped("la sesion cambio; hace falta volver a autorizar")
            try:
                seq = json.loads(lector.limited(carpeta / "latest.json", 8192))["seq"]
            except (OSError, ValueError, KeyError):
                seq = ultimo
            r = sa.active_snapshot(a.raiz, verificar, nacer, max_age=86400, expected_id=sesion) if seq != ultimo else None
        except lector.Stopped as e:
            emitir("vista_fin", motivo=str(e)); return 3
        if r is None:
            time.sleep(.03); continue
        d = json.loads(r); t_leido = time.time()
        if ultimo:
            saltados += max(0, d["seq"] - ultimo - 1)
        ultimo = d["seq"]; leidos += 1
        img = cv2.imdecode(np.frombuffer(base64.b64decode(d["png_base64"]), np.uint8), cv2.IMREAD_COLOR)
        if img is None:
            continue
        if a.cuadro:
            mini = img
            lado = max(img.shape[:2])
            if lado > 1600:
                mini = cv2.resize(img, None, fx=1600 / lado, fy=1600 / lado, interpolation=cv2.INTER_AREA)
            ok, jpg = cv2.imencode(".jpg", mini, [cv2.IMWRITE_JPEG_QUALITY, 88])
            if a.volcado:
                (a.volcado / f"{ultimo:06d}.jpg").write_bytes(jpg.tobytes())
            tmp = a.cuadro.with_suffix(".tmp"); tmp.write_bytes(jpg.tobytes())
            try:
                os.replace(tmp, a.cuadro)
                emitir("cuadro", seq=ultimo, t_captura=d["received_utc_epoch"], t_leido=t_leido)
            except PermissionError:
                pass
        if escenas:
            escenas.poner(img, d["received_utc_epoch"])
        with turno:                      # la lectura de texto va aparte: un video cambia todo el cuadro y no debe frenar la vista
            pendiente[0] = (img, ultimo, d["received_utc_epoch"], t_leido, leidos, saltados); turno.notify()


if __name__ == "__main__":
    raise SystemExit(main())
