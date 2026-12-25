"""GRIFO del sonido. Va entre el puente de Audio 0.2 y oido.py (ambos sin cambios) para poder silenciar de verdad:
en silencio la captura se cierra, no solo se ignora. Obedece a un archivo: "1" = escuchar, "0" = silencio, no existe = terminar.
Uso: grifo.py ARCHIVO_DE_PERMISO comando del puente..."""
import os, struct, subprocess, sys, threading, time
from pathlib import Path

CAB = struct.Struct("<4sIIIQQ")          # cabecera BSA1 del puente: 32 bytes; despues, frames * 4 bytes
SIN_VENTANA = 0x08000000 if sys.platform == "win32" else 0
permiso = Path(sys.argv[1]); orden = sys.argv[2:]
estado = ["0"]; fin = threading.Event(); hijo = [None]


def leer_permiso():
    try:
        t = permiso.read_text(encoding="ascii").strip()
        return t if t in ("0", "1") else estado[0]      # vacio = se esta escribiendo
    except FileNotFoundError:
        return None
    except OSError:
        return estado[0]


def cortar():
    p = hijo[0]
    if p:
        try:
            p.stdin.close()                             # contrato de Audio 0.2: cerrar stdin detiene la captura
        except OSError:
            pass


def vigilar():
    while not fin.is_set():
        e = leer_permiso()
        if e is None:
            fin.set()
        else:
            estado[0] = e
        if e != "1":
            cortar()
        time.sleep(.04)


def padre():
    while sys.stdin.buffer.read(4096):
        pass
    fin.set(); cortar()


def exacto(f, n):
    b = b""
    while len(b) < n:
        c = f.read(n - len(b))
        if not c:
            return None
        b += c
    return b


threading.Thread(target=vigilar, daemon=True).start()
threading.Thread(target=padre, daemon=True).start()
salida = sys.stdout.buffer; codigo = 0
while not fin.is_set():
    if estado[0] != "1":
        time.sleep(.04); continue
    p = subprocess.Popen(orden, stdin=subprocess.PIPE, stdout=subprocess.PIPE, creationflags=SIN_VENTANA); hijo[0] = p
    while True:
        c = exacto(p.stdout, CAB.size)
        if c is None:
            break
        pcm = exacto(p.stdout, CAB.unpack(c)[1] * 4)
        if pcm is None:
            break
        if estado[0] == "1" and not fin.is_set():       # solo bloques enteros: nunca se corta uno por la mitad
            try:
                salida.write(c + pcm); salida.flush()
            except OSError:
                fin.set(); cortar(); break
    try:
        r = p.wait(3)
    except subprocess.TimeoutExpired:
        p.kill(); r = 0                                 # solo el puente que abrio este proceso
    hijo[0] = None
    if estado[0] == "1" and not fin.is_set():           # termino solo: la aplicacion se cerro (4) o fallo
        codigo = r or 4; break
fin.set()
os._exit(codigo)
