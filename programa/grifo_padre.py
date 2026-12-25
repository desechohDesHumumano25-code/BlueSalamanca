"""Si la ventana muere de golpe, este proceso termina aunque todavia este cargando. No usa la entrada estandar: eso bloquearia la carga de OpenCV."""
import ctypes, os, sys, threading


def _vigilar(pid):
    K = ctypes.WinDLL("kernel32"); K.OpenProcess.restype = ctypes.c_void_p; K.WaitForSingleObject.argtypes = [ctypes.c_void_p, ctypes.c_uint]
    h = K.OpenProcess(0x100000, False, pid)
    if h:
        K.WaitForSingleObject(h, 0xFFFFFFFF)
    threading.Event().wait(1.5); os._exit(0)      # deja tiempo al cierre normal, que ademas borra las imagenes


if sys.platform == "win32" and os.environ.get("BSA_PANEL"):
    threading.Thread(target=_vigilar, args=(int(os.environ["BSA_PANEL"]),), daemon=True).start()
