"""Rutas, reloj y mensajes comunes. No importa modelos ni captura nada."""
import json, os, sys, threading, time
from pathlib import Path

sys.dont_write_bytecode = True          # no dejar __pycache__ en las carpetas aprobadas
AQUI = Path(__file__).resolve().parent
LAB = AQUI.parent.parent
VISION = Path(os.environ.get("BSA_VISION") or AQUI.parent / "vision")
TEXTO = Path(os.environ.get("BSA_TEXTO") or AQUI / "texto.py")
TEXTO_SHA256 = "4305a4e38120d38e993e92f4baf40d140a1d6c22f1c6082fb76823337c6e15f9"   # Texto 0.1 aprobado
MODELOS = Path(os.environ.get("BSA_MODELOS") or AQUI / "modelos")
ESTADO = AQUI / "datos" / "estado.json"
LATIDO = 3.0
SIN_VENTANA = 0x08000000 if sys.platform == "win32" else 0

_candado = threading.Lock()


def emitir(ev, **campos):
    """Una linea JSON por stdout hacia el proceso principal."""
    linea = json.dumps(dict(ev=ev, t=time.time(), **campos), ensure_ascii=False)
    with _candado:
        try:
            sys.stdout.write(linea + "\n")
            sys.stdout.flush()
        except (OSError, ValueError):
            os._exit(0)      # el principal ya no existe: no seguir capturando


def utf8():
    for s in (sys.stdin, sys.stdout, sys.stderr):
        if s is not None and hasattr(s, "reconfigure"):
            s.reconfigure(encoding="utf-8", errors="replace")


def escribir_json(ruta, obj):
    """Reemplazo atomico, sin fsync: es estado efimero, no un documento."""
    ruta.parent.mkdir(exist_ok=True)
    tmp = ruta.with_name(f"{ruta.name}.{os.getpid()}.tmp")
    tmp.write_text(json.dumps(obj, ensure_ascii=False), encoding="utf-8")
    for n in range(20):
        try:
            os.replace(tmp, ruta)
            return True
        except PermissionError:          # otro lector lo tiene abierto en Windows
            time.sleep(0.01)
    tmp.unlink(missing_ok=True)
    return False


def vigilar_padre(al_cerrar):
    """Si stdin se cierra (STOP o caida del principal) se termina. Devuelve los pedidos JSON recibidos."""
    import queue
    pedidos = queue.Queue()

    def bucle():
        for linea in sys.stdin:
            try:
                pedidos.put(json.loads(linea))
            except ValueError:
                pass
        al_cerrar()
    threading.Thread(target=bucle, daemon=True).start()
    return pedidos
