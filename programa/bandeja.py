"""Icono junto al reloj. Vive en su propio hilo y no toca la ventana: deja los pedidos en una cola que lee el panel.
Clic: abrir. Boton derecho: menu. El punto de color dice el estado."""
import collections, ctypes, struct, threading
from ctypes import wintypes as w

CLASE = "BlueSalamancaBandeja"; AVISO, ABRIR, PONER, QUITAR = 0x8001, 0x8002, 0x8003, 0x8004
U = ctypes.WinDLL("user32", use_last_error=True); S = ctypes.WinDLL("shell32"); K = ctypes.WinDLL("kernel32")
LR = ctypes.c_ssize_t; PROC = ctypes.WINFUNCTYPE(LR, w.HWND, w.UINT, w.WPARAM, w.LPARAM)


class Clase(ctypes.Structure):
    _fields_ = [("estilo", w.UINT), ("proc", PROC), ("a", ctypes.c_int), ("b", ctypes.c_int), ("inst", w.HINSTANCE), ("icono", w.HANDLE), ("cursor", w.HANDLE), ("fondo", w.HANDLE), ("menu", w.LPCWSTR), ("nombre", w.LPCWSTR)]


class Icono(ctypes.Structure):
    _fields_ = [("cb", w.DWORD), ("h", w.HWND), ("id", w.UINT), ("que", w.UINT), ("msg", w.UINT), ("icono", w.HANDLE), ("tip", w.WCHAR * 128), ("estado", w.DWORD), ("mascara", w.DWORD), ("info", w.WCHAR * 256), ("version", w.UINT), ("titulo", w.WCHAR * 64), ("tipo", w.DWORD), ("guid", ctypes.c_byte * 16), ("globo", w.HANDLE)]


def _f(f, r, *a):
    f.restype = r; f.argtypes = a


_f(U.DefWindowProcW, LR, w.HWND, w.UINT, w.WPARAM, w.LPARAM); _f(U.CreateWindowExW, w.HWND, w.DWORD, w.LPCWSTR, w.LPCWSTR, w.DWORD, *[ctypes.c_int] * 4, w.HWND, w.HANDLE, w.HINSTANCE, w.LPVOID)
_f(U.CreateIconFromResourceEx, w.HANDLE, ctypes.c_char_p, w.DWORD, w.BOOL, w.DWORD, ctypes.c_int, ctypes.c_int, w.UINT); _f(U.PostMessageW, w.BOOL, w.HWND, w.UINT, w.WPARAM, w.LPARAM); _f(U.FindWindowW, w.HWND, w.LPCWSTR, w.LPCWSTR)
_f(U.CreatePopupMenu, w.HANDLE); _f(U.AppendMenuW, w.BOOL, w.HANDLE, w.UINT, ctypes.c_size_t, w.LPCWSTR); _f(U.TrackPopupMenu, w.BOOL, w.HANDLE, w.UINT, ctypes.c_int, ctypes.c_int, ctypes.c_int, w.HWND, w.LPVOID); _f(U.DestroyMenu, w.BOOL, w.HANDLE)
_f(U.SetMenuDefaultItem, w.BOOL, w.HANDLE, w.UINT, w.UINT); _f(U.SetForegroundWindow, w.BOOL, w.HWND); _f(K.GetModuleHandleW, w.HINSTANCE, w.LPCWSTR); _f(S.Shell_NotifyIconW, w.BOOL, w.DWORD, ctypes.POINTER(Icono))


def dibujar(color, n=32):
    """Disco azul con el punto de estado dentro, con bordes suaves."""
    rgb = lambda c: tuple(int(c[i:i + 2], 16) for i in (1, 3, 5)); fuera, dentro = rgb("#2f5d8c"), rgb(color); b = bytearray(); m = (n - 1) / 2
    for y in range(n - 1, -1, -1):
        for x in range(n):
            d = ((x - m) ** 2 + (y - m) ** 2) ** .5; a = max(0., min(1., n / 2 - d)); k = max(0., min(1., n * .31 - d + .5)); r, g, z = (round(f + (p - f) * k) for f, p in zip(fuera, dentro)); b += bytes((z, g, r, round(a * 255)))
    datos = struct.pack("<IiiHHIIiiII", 40, n, 2 * n, 1, 32, 0, 0, 0, 0, 0, 0) + bytes(b) + bytes(n * n // 8)
    return U.CreateIconFromResourceEx(datos, len(datos), True, 0x30000, U.GetSystemMetrics(49), U.GetSystemMetrics(50), 0)


def despertar():
    """Desde una segunda apertura: que la que ya esta abierta se muestre."""
    h = U.FindWindowW(CLASE, None); return bool(h and U.PostMessageW(h, ABRIR, 0, 0))


class Bandeja:
    def __init__(self):
        self.pedidos = collections.deque(); self.h = None; self.puesto = False; self.quiere = None; self.globo = ""; self.menu = lambda: [("abrir", "Abrir")]; self.iconos = {}
        self.listo = threading.Event(); self.libre = threading.Event(); self.libre.set(); self.fuera = threading.Event(); threading.Thread(target=self._hilo, daemon=True).start(); self.listo.wait(3)

    def _pedir(self, m):
        self.libre.clear(); return bool(self.h and U.PostMessageW(self.h, m, 0, 0))

    def poner(self, color, tip, globo=""):
        """No espera a Windows: self.puesto dice si el icono ya esta. Si fallo, se vuelve a pedir en la vuelta siguiente."""
        nuevo = (color, tip[:127]); self.globo = globo or self.globo
        if self.libre.is_set() and not (self.puesto and nuevo == self.quiere):
            self.quiere = nuevo; self._pedir(PONER)

    def quitar(self, espera=0.):
        self.quiere = None; self.fuera.clear(); self._pedir(QUITAR) and espera and self.fuera.wait(espera)      # fuera: solo lo marca este pedido, no uno anterior

    # --- todo lo de abajo corre en el hilo del icono ----------------------
    def _aplicar(self):
        q = self.quiere; d = Icono(cb=ctypes.sizeof(Icono), h=self.h, id=1)
        if q is None:
            if self.puesto:
                S.Shell_NotifyIconW(2, ctypes.byref(d)); self.puesto = False
            return
        if q[0] not in self.iconos:
            self.iconos[q[0]] = dibujar(q[0])
        d.que = 7; d.msg = AVISO; d.icono = self.iconos[q[0]]; d.tip = q[1]
        if self.globo:
            d.que |= 16; d.titulo = "BlueSalamanca"; d.info = self.globo[:255]; d.tipo = 0x10; self.globo = ""      # sin ruido
        self.puesto = bool(S.Shell_NotifyIconW(1 if self.puesto else 0, ctypes.byref(d)))

    def _menu(self):
        M = U.CreatePopupMenu(); ops = self.menu()
        for i, (_, t) in enumerate(ops, 1):
            U.AppendMenuW(M, 0 if t else 0x800, i, t or None)
        p = w.POINT(); U.GetCursorPos(ctypes.byref(p)); U.SetMenuDefaultItem(M, 1, 0); U.SetForegroundWindow(self.h)
        i = U.TrackPopupMenu(M, 0x182, p.x, p.y, 0, self.h, None); U.PostMessageW(self.h, 0, 0, 0); U.DestroyMenu(M)
        if i:
            self.pedidos.append(ops[i - 1][0])

    def _mensaje(self, h, m, a, b):
        try:
            if m == AVISO:
                if b in (0x202, 0x203):
                    self.pedidos.append("abrir")
                elif b == 0x205:
                    self._menu()
                return 0
            if m == ABRIR:
                self.pedidos.append("abrir"); return 0
            if m in (PONER, QUITAR):
                self._aplicar(); self.libre.set(); m == QUITAR and self.fuera.set(); return 0
            if m == self.reinicio:                               # el Explorador se reinicio: volver a ponerlo
                q, self.quiere = self.quiere, None; self.puesto = True; self._aplicar(); self.quiere = q; self._aplicar(); return 0
        except Exception:
            self.libre.set(); self.fuera.set(); return 0
        return U.DefWindowProcW(h, m, a, b)

    def _hilo(self):
        self.reinicio = U.RegisterWindowMessageW("TaskbarCreated"); self._p = PROC(self._mensaje); i = K.GetModuleHandleW(None)
        U.RegisterClassW(ctypes.byref(Clase(proc=self._p, inst=i, nombre=CLASE))); self.h = U.CreateWindowExW(0, CLASE, "BlueSalamanca", 0, 0, 0, 0, 0, None, None, i, None); self.listo.set(); g = w.MSG()
        while self.h and U.GetMessageW(ctypes.byref(g), None, 0, 0) > 0:
            U.DispatchMessageW(ctypes.byref(g))
