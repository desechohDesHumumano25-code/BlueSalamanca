"""GUARDIAN. Espera sin hacer nada. Si la ventana muere de golpe, borra lo ultimo visto y oido. Si se cierra bien, recibe "fin" y se va.
Solo borra dentro de esta carpeta, y solo lo que ya existia al morir la ventana."""
import sys
sys.dont_write_bytecode = True
import shutil, time
from pathlib import Path
AQUI = Path(__file__).resolve().parents[1] / "datos"
if sys.stdin.read().strip() != "fin":
    t = time.time()
    try:
        import chat; chat.recuperar()         # la app ChatGPT no se queda recortada
    except Exception:
        pass
    time.sleep(1.2)          # los procesos del motor terminan solos en menos de 1 s
    restos = [AQUI / "vivo" / n for n in ("ahora.jpg", "ahora.jpg.tmp", "ahora.txt", "ahora.tmp")] + [AQUI / "estado.json", AQUI / "respuesta" / "respuesta.txt"]
    restos += [p for g in ("BlueLab-WGC-selected-*", "BSA_Percepcion_*", "oido_*.txt") for p in (AQUI / "sesion").glob(g)]
    for _ in range(20):
        quedan = False
        for p in restos:
            try:
                if not p.exists() or p.stat().st_mtime > t + 1:       # posterior: es de una ventana nueva
                    continue
                shutil.rmtree(p) if p.is_dir() else p.unlink()
            except OSError:
                quedan = True                 # en uso todavia
        if not quedan:
            break
        time.sleep(.2)
