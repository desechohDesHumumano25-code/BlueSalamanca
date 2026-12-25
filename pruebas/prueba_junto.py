"""Todo a la vez, en Windows: chat con la app ChatGPT real (no escribe en ella), un Edge aparte con video y voz, burbuja, silencio, pausa y memoria. No mueve el raton. Uso: prueba_junto.py CARPETA VIDEO_CON_VOZ"""
import ctypes, json, os, shutil, subprocess, sys, tempfile, time, urllib.request
from pathlib import Path
A = Path(__file__).resolve().parents[1] / "programa"; sys.path.insert(0, str(A)); sys.dont_write_bytecode = True
import panel, chat, psutil
from ctypes import wintypes as w
U = ctypes.WinDLL("user32"); U.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4)); U.WindowFromPoint.argtypes = [w.POINT]; U.WindowFromPoint.restype = w.HWND; U.GetAncestor.argtypes = [w.HWND, w.UINT]; U.GetAncestor.restype = w.HWND
D = Path(sys.argv[1]); panel.AJUSTES = D / "aj11.json"; panel.AJUSTES.unlink(missing_ok=True); panel.DATOS.mkdir(exist_ok=True); VIVO = panel.VIVO; ok = []; T0 = time.time(); yo = psutil.Process()


def ver(c, q):
    ok.append(bool(c)); print(f"{time.time() - T0:5.1f}s {'PASS ' if c else 'FALLA'} {q}", flush=True); return c


def esp(f, n=4):
    fin = time.time() + n
    while time.time() < fin:
        P.root.update()
        try:
            if f():
                return True
        except (OSError, ValueError, KeyError, psutil.Error):
            pass
        time.sleep(.01)
    return False


def foto(n, x, y, a, b):
    from PIL import ImageGrab
    esp(lambda: 0, .3); ImageGrab.grab((x, y, x + a, y + b), all_screens=True).save(D / f"{n}.png")


fp = lambda n: foto(n, P.root.winfo_x(), P.root.winfo_y(), P.root.winfo_width(), P.root.winfo_height())
puente = lambda: [p for p in yo.children(recursive=True) if p.name().lower() == "audiolab.exe"]
oidos = lambda: [p for p in yo.children(recursive=True) if "oido_listo.py" in " ".join(p.cmdline())]
mem = lambda: sum(p.memory_info().rss for p in [yo] + yo.children(recursive=True) if p.is_running() and p.name().lower() != "msedge.exe") / 1e6
txt = lambda: (VIVO / "ahora.txt").read_text(encoding="utf-8-sig") if (VIVO / "ahora.txt").exists() else ""
h = chat.buscar(); assert h, "abre antes la app ChatGPT"; est = lambda: (lambda s: (U.GetWindowPlacement(w.HWND(h), ctypes.byref(s)), (s.r.left, s.r.top, s.r.right, s.r.bottom), U.GetWindowLongW(w.HWND(h), -20) & ~0x100)[1:])(chat.Sitio(ctypes.sizeof(chat.Sitio))); antes = est()
VIDEO = Path(sys.argv[2]).resolve(); PUERTO = 42392; d = Path(tempfile.mkdtemp(prefix="BSA_edge_")); X, Y = d / "a.html", d / "b.html"
X.write_text(f'<meta charset=utf-8><title>Prueba A video</title><body style="margin:0;background:#024;color:#fff;font:40px Arial">ZAFIRO 7310<br><video src="{VIDEO.as_uri()}#t=60" autoplay loop width=700></video>', encoding="utf-8"); Y.write_text("<meta charset=utf-8><title>Prueba B privada</title><h1>SECRETO 4821", encoding="utf-8")
edge = subprocess.Popen([str(Path(os.environ["ProgramFiles(x86)"]) / "Microsoft/Edge/Application/msedge.exe"), f"--user-data-dir={d / 'perfil'}", f"--remote-debugging-port={PUERTO}", "--no-first-run", "--no-default-browser-check", "--disable-sync", "--autoplay-policy=no-user-gesture-required", "--disable-features=msEdgeFirstRunExperience,CalculateNativeWinOcclusion", "--disable-backgrounding-occluded-windows", "--window-size=800,620", "--window-position=20,20", X.as_uri(), Y.as_uri()])
web = lambda r: urllib.request.urlopen(f"http://127.0.0.1:{PUERTO}/json{r}", timeout=3).read().decode(); pag = {}
P = panel.Panel(); P.root.update(); hijos = []
try:
    def paginas():
        pag.update({x["title"]: x["id"] for x in json.loads(web("")) if x["type"] == "page"}); return len({"Prueba A video", "Prueba B privada"} & set(pag)) == 2
    P.abrir_chat(); ver(esp(lambda: P.chat.r and P.chat.r.winfo_viewable(), 12), "el chat se abre en pequeno"); esp(lambda: 0, .8); r = chat.rect(h); ver(r[2:] == (480, 600) and U.GetWindowLongW(w.HWND(h), -20) & 8, f"480 x 600 y encima, a los {time.time() - T0:.1f} s"); ver(mem() < 140, f"con el chat: {mem():.0f} MB entre todos los procesos")
    ver(esp(paginas, 20), "Edge de prueba con dos pestanas"); ir = lambda t: web("/activate/" + pag[t]); ir("Prueba A video"); t = time.time(); P.ir("lista"); ver(P.l_lista.cget("text").startswith("Preparando"), "la lista avisa mientras carga"); fp("j0")
    ver(esp(lambda: P.lista, 15), f"vision lista en {time.time() - t:.1f} s sin congelar"); i = next((k for k, (z, n) in enumerate(P.lista) if n.startswith("Prueba A video")), None); ver(i is not None and all(z.hwnd != h and z.pid != os.getpid() for z, _ in P.lista), "ofrece el Edge y no ofrece ni el chat ni a si misma")
    P.lb.selection_set(i); t = time.time(); P.elegir(); ver(esp(lambda: (VIVO / "ahora.jpg").exists() and "[imagen" in txt(), 30), f"primera imagen a los {time.time() - t:.1f} s"); ver(esp(lambda: P.motor.suena, 40), f"primer sonido a los {time.time() - t:.1f} s (compartiendo nada mas abrir)"); ver(esp(lambda: "VOZ" in txt(), 25), f"voz en texto a los {time.time() - t:.1f} s"); fp("j1"); hijos = yo.children(recursive=True)
    panel.RESPUESTA.write_text("Es una persona que explica cómo escribe en Wikipedia.", encoding="utf-8"); ver(esp(lambda: P.bur.visible, 3), "la burbuja sale mientras comparte"); foto("j2", *r)
    pt = w.POINT(r[0] + 240, r[1] + 300); arriba = lambda: U.GetAncestor(U.WindowFromPoint(pt), 2); a = arriba(); P.chat.traspasar(True); esp(lambda: 0, .4); z = arriba(); barra = U.GetAncestor(U.WindowFromPoint(w.POINT(r[0] + 60, r[1] + 20)), 2); foto("j3", *r); P.chat.traspasar(False); esp(lambda: 0, .3); ver(a == h and z != h and barra == U.GetAncestor(w.HWND(P.chat.r.winfo_id()), 2) and arriba() == h, "Traspasar en el chat: clics a lo de atras, la barra responde y se quita")
    P.silenciar(); ver(esp(lambda: not puente(), 3) and esp(lambda: "silenciado" in txt().splitlines()[0], 3), "No oir cierra la captura del sonido"); P.silenciar(); ver(esp(puente, 6), "volver a oir")
    ir("Prueba B privada"); ver(esp(lambda: P.c.pausa, 4) and esp(lambda: not puente(), 3), "otra pestana: pausa imagen y sonido"); fp("j4"); ir("Prueba A video"); ver(esp(lambda: not P.c.pausa, 4), "al volver sigue sola")
    P.aj["oir"] = False; P.cambiar_oir(); ver(esp(lambda: P.viva() and not oidos() and (VIVO / "ahora.jpg").exists() and P.motor.t_cuadro and "apagado en Ajustes" in P.situacion()[1], 20), "apagar el sonido en Ajustes: sigue la imagen y se suelta su memoria"); n = P.motor.t_cuadro; P.minimizar(); esp(lambda: P.oculta, 9); ver(esp(lambda: P.motor.t_cuadro != n, 6) and P.oculta and [k for k, _ in P.menu_bandeja()][2:4] == ["silenciar", "detener"], "guardada en el icono sigue compartiendo"); P.mostrar()
    t = time.time(); P.detener(); ver(esp(lambda: not list(VIVO.glob("*")), 5), f"Detener borra todo en {time.time() - t:.1f} s"); panel.REPOSO = 2; m = mem(); ver(esp(lambda: P.motor is None and P.apagado.is_set(), 20), f"sin usarlo suelta la memoria: {m:.0f} -> {mem():.0f} MB"); panel.REPOSO = 180
    t = time.time(); P.ir("lista"); ver(esp(lambda: P.lista, 12), f"y vuelve a cargar solo en {time.time() - t:.1f} s"); hijos += yo.children(recursive=True)
except Exception:
    import traceback; traceback.print_exc(); ver(False, "la prueba se interrumpio")
finally:
    subprocess.run(["taskkill", "/PID", str(edge.pid), "/T", "/F"], capture_output=True)      # solo el Edge de esta prueba
    P.cerrar(); ver(esp(P.listo_cierre.is_set, 20), "cierra"); time.sleep(.8); ver(est() == antes and not chat.ANTES.exists(), "la app ChatGPT queda como estaba"); mios = [p for p in hijos if p.is_running() and p.name().lower() != "msedge.exe"]; ver(not mios, "no queda ningun proceso"); ver(not list(VIVO.glob("*")) and not list(panel.SESION.glob("B*")), "no queda contenido en disco")
    shutil.rmtree(d, ignore_errors=True); print(f"TOTAL {sum(ok)} PASS, {len(ok) - sum(ok)} FALLA", flush=True); os._exit(not all(ok))
