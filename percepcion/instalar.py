"""Prepara el prototipo SOLO dentro de esta carpeta: entorno Python propio y modelos con SHA-256 verificado.
No instala servicios, no toca el Python del sistema, no pide administrador. Deshacer = borrar esta carpeta."""
import hashlib, http.client, os, subprocess, sys, tarfile, time, urllib.error, urllib.request, venv
from pathlib import Path


def D(es, en):
    """El texto en el idioma de Windows."""
    if os.name != "nt":
        return es
    import ctypes
    return es if ctypes.windll.kernel32.GetUserDefaultUILanguage() & 0x3ff == 10 else en


AQUI = Path(__file__).resolve().parent; M = AQUI / "modelos"; E = AQUI / "entorno"
B = "https://github.com/k2-fsa/sherpa-onnx/releases/download/"
MODELOS = [  # nombre, url, sha256, MB, archivos
    ("silero_vad.onnx", B + "asr-models/silero_vad.onnx", "9e2449e1087496d8d4caba907f23e0bd3f78d91fa552479bb9c23ac09cbb1fd6", 1, None),
    ("sherpa-onnx-streaming-zipformer-es-kroko-2025-08-06", B + "asr-models/sherpa-onnx-streaming-zipformer-es-kroko-2025-08-06.tar.bz2", "31b2230a95d23290b308b393da930015a4b2105cb3abb9367aed35f7fcf29cf1", 119, ["encoder.onnx", "decoder.onnx", "joiner.onnx", "tokens.txt", "README.md"]),
    ("sherpa-onnx-zipformer-small-audio-tagging-2024-04-15", B + "audio-tagging-models/sherpa-onnx-zipformer-small-audio-tagging-2024-04-15.tar.bz2", "07e2fafcdcbc461f2816188d9b0bbafced12584030cf67d5652e549ef256a2c6", 106, ["model.int8.onnx", "class_labels_indices.csv", "README.md"]),
    ("sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8", B + "asr-models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8.tar.bz2", "46d1344b2f1ec4caf879625f21cba990e52b45832405c4ac4cac3172e5fbf3f9", 466, ["README.md", "tokens.txt", "decoder.int8.onnx", "joiner.int8.onnx", "encoder.int8.weights", "encoder.int8.onnx"]),
]


def bajar(url, destino, sha, intentos=8, pausa=5):
    """Reintenta y continua donde se corto. Solo acepta el archivo si el SHA-256 coincide."""
    tmp = destino.with_name(destino.name + ".parcial"); total = 0; fallos = 0
    while True:
        n = tmp.stat().st_size if tmp.exists() else 0
        try:
            r = urllib.request.urlopen(urllib.request.Request(url, headers={"Range": f"bytes={n}-"} if n else {}), timeout=60)
            with r:
                if n and r.status != 206:
                    n = 0                                   # el servidor no continua: empezar de nuevo
                total = n + int(r.headers.get("Content-Length") or 0)
                with open(tmp, "ab" if n else "wb") as f:
                    while b := r.read(1 << 20):
                        f.write(b); n += len(b); fallos = 0
                        print(f"\r   {n >> 20} {D('de', 'of')} {total >> 20} MB", end="", flush=True)
            if n >= total:
                break
            raise OSError(D("descarga incompleta", "incomplete download"))
        except urllib.error.HTTPError as e:
            if e.code == 416:
                break                                       # ya estaba completo
            error = e
        except (OSError, http.client.HTTPException) as e:
            error = e
        fallos += 1
        if fallos >= intentos:
            raise SystemExit(D(f"\nSin conexion con la descarga ({error}).\nLo ya bajado se conserva: revisa internet y vuelve a abrir Instalar.cmd", f"\nCan't reach the download ({error}).\nWhat was downloaded is kept: check your internet and open Instalar.cmd again"))
        print(D(f"\n   Se corto la conexion. Reintento {fallos} de {intentos - 1} en {pausa} s...", f"\n   Connection lost. Retry {fallos} of {intentos - 1} in {pausa} s..."), flush=True); time.sleep(pausa)
    print()
    h = hashlib.sha256()
    with open(tmp, "rb") as f:
        while b := f.read(1 << 20):
            h.update(b)
    if h.hexdigest() != sha:
        tmp.unlink(); raise ValueError(D("SHA-256 distinto: el archivo publicado cambio o llego danado. No se usa.", "SHA-256 mismatch: the published file changed or arrived damaged. Not used."))
    os.replace(tmp, destino)


def main():
    if sys.version_info < (3, 12):
        raise SystemExit(D("Hace falta Python 3.12 o posterior.", "Python 3.12 or later is required."))
    ligero = "--ligero" in sys.argv
    print(D("1/2 Entorno propio en", "1/2 Own environment in"), E)
    py = E / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
    if not py.exists():
        venv.create(E, with_pip=True)
    subprocess.run([str(py), "-m", "pip", "install", "--disable-pip-version-check", "-q", "--only-binary=:all:", "-r", str(AQUI / "requisitos.txt")], check=True)
    print(D("2/2 Modelos en", "2/2 Models in"), M); M.mkdir(exist_ok=True)
    for nombre, url, sha, mb, archivos in MODELOS:
        if ligero and "parakeet" in nombre:
            continue
        fin = M / nombre
        if fin.is_file() or (fin.is_dir() and all((fin / a).exists() for a in archivos)):
            print(D("  ya esta:", "  already there:"), nombre); continue
        print(f"  {nombre} ({mb} MB)")
        if archivos is None:
            bajar(url, fin, sha); continue
        tar = M / (nombre + ".tar.bz2")
        try:
            bajar(url, tar, sha)
        except ValueError as e:
            if "parakeet" not in nombre:
                raise SystemExit(f"{nombre}: {e}")
            print(D(f"  AVISO: {e}\n  Sigo en modo ligero (mas errores de palabra). Avisa a quien mantiene este prototipo.", f"  NOTE: {e}\n  Continuing in light mode (more word errors). Please tell the maintainer.")); continue
        fin.mkdir(exist_ok=True)
        with tarfile.open(tar) as t:            # solo los archivos esperados, por nombre exacto
            for a in archivos:
                with t.extractfile(f"{nombre}/{a}") as o, open(fin / (a + ".parcial"), "wb") as d:
                    while b := o.read(1 << 20):
                        d.write(b)
                os.replace(fin / (a + ".parcial"), fin / a)
        tar.unlink()
    print(D("\nLISTO. Ahora abre BlueSalamanca.cmd", "\nDONE. Now open BlueSalamanca.cmd"))


if __name__ == "__main__":
    main()
