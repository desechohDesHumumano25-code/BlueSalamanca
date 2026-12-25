"""EXPERIMENTO Windows: una ventana normal elegida explícitamente, solo lectura."""
import base64, ctypes, inspect, os, re, sys, tempfile, threading, time, math
from pathlib import Path
from laboratorio import Latest, Session, NativeStop, png_code
from seleccion import Identity, Selection, start_native
from politica_ventana import eligible
from pendiente import Pendiente
from codificar import codificar

def win_api(fixture_ref):
    from ctypes import wintypes as w
    U=ctypes.WinDLL("user32",use_last_error=True)
    K=ctypes.WinDLL("kernel32",use_last_error=True)
    D=ctypes.WinDLL("dwmapi",use_last_error=True)
    A=ctypes.WinDLL("advapi32",use_last_error=True)
    for name,args,result in [
        ("GetForegroundWindow",[],w.HWND),("GetAncestor",[w.HWND,w.UINT],w.HWND),
        ("IsWindow",[w.HWND],w.BOOL),("IsWindowVisible",[w.HWND],w.BOOL),
        ("IsIconic",[w.HWND],w.BOOL),
        ("GetWindowThreadProcessId",[w.HWND,ctypes.POINTER(w.DWORD)],w.DWORD),
        ("GetWindowTextW",[w.HWND,w.LPWSTR,ctypes.c_int],ctypes.c_int),
        ("GetClassNameW",[w.HWND,w.LPWSTR,ctypes.c_int],ctypes.c_int),
        ("GetDesktopWindow",[],w.HWND),("GetShellWindow",[],w.HWND),
        ("GetWindowRect",[w.HWND,ctypes.POINTER(w.RECT)],w.BOOL),
        ("GetWindowDisplayAffinity",[w.HWND,ctypes.POINTER(w.DWORD)],w.BOOL)]:
        fn=getattr(U,name);fn.argtypes=args;fn.restype=result
    K.OpenProcess.argtypes=[w.DWORD,w.BOOL,w.DWORD];K.OpenProcess.restype=w.HANDLE
    K.CloseHandle.argtypes=[w.HANDLE];K.CloseHandle.restype=w.BOOL
    K.GetProcessTimes.argtypes=[w.HANDLE]+[ctypes.POINTER(w.FILETIME)]*4;K.GetProcessTimes.restype=w.BOOL
    K.QueryFullProcessImageNameW.argtypes=[w.HANDLE,w.DWORD,w.LPWSTR,ctypes.POINTER(w.DWORD)]
    K.QueryFullProcessImageNameW.restype=w.BOOL
    D.DwmGetWindowAttribute.argtypes=[w.HWND,w.DWORD,ctypes.c_void_p,w.DWORD]
    D.DwmGetWindowAttribute.restype=ctypes.c_long
    getlong=getattr(U,"GetWindowLongPtrW",U.GetWindowLongW)
    getlong.argtypes=[w.HWND,ctypes.c_int];getlong.restype=ctypes.c_ssize_t
    K.GetCurrentProcess.argtypes=[];K.GetCurrentProcess.restype=w.HANDLE
    A.OpenProcessToken.argtypes=[w.HANDLE,w.DWORD,ctypes.POINTER(w.HANDLE)];A.OpenProcessToken.restype=w.BOOL
    A.GetTokenInformation.argtypes=[w.HANDLE,w.DWORD,w.LPVOID,w.DWORD,ctypes.POINTER(w.DWORD)];A.GetTokenInformation.restype=w.BOOL
    A.EqualSid.argtypes=[ctypes.c_void_p,ctypes.c_void_p];A.EqualSid.restype=w.BOOL
    A.GetSidSubAuthorityCount.argtypes=[ctypes.c_void_p];A.GetSidSubAuthorityCount.restype=ctypes.POINTER(ctypes.c_ubyte)
    A.GetSidSubAuthority.argtypes=[ctypes.c_void_p,w.DWORD];A.GetSidSubAuthority.restype=ctypes.POINTER(w.DWORD)
    def token_info(token,klass):
        n=w.DWORD()
        A.GetTokenInformation(token,klass,None,0,ctypes.byref(n))
        if not 0<n.value<=65536:return None
        buf=ctypes.create_string_buffer(n.value)
        if not A.GetTokenInformation(token,klass,buf,n.value,ctypes.byref(n)):return None
        return buf
    def security(proc):
        own=w.HANDLE();target=w.HANDLE()
        try:
            if not A.OpenProcessToken(K.GetCurrentProcess(),8,ctypes.byref(own)) or not A.OpenProcessToken(proc,8,ctypes.byref(target)):return False,False,True
            u1,u2=token_info(own,1),token_info(target,1)
            integ,elev=token_info(target,25),token_info(target,20)
            if any(x is None for x in (u1,u2,integ,elev)):return False,False,True
            ptr=lambda buf:ctypes.cast(buf,ctypes.POINTER(ctypes.c_void_p))[0]
            sid=ptr(integ);count=A.GetSidSubAuthorityCount(sid)
            if not count or not count[0]:return False,False,True
            rid=A.GetSidSubAuthority(sid,count[0]-1)
            if not rid:return False,False,True
            # Medium/low integrity only, same SID, reject elevated target explicitly.
            privileged=rid[0]>=0x3000 or bool(ctypes.cast(elev,ctypes.POINTER(w.DWORD))[0])
            return True,bool(A.EqualSid(ptr(u1),ptr(u2))),privileged
        finally:
            if own:K.CloseHandle(own)
            if target:K.CloseHandle(target)
    def title(hwnd):
        b=ctypes.create_unicode_buffer(512);U.GetWindowTextW(hwnd,b,512);return b.value

    def probe(hwnd):
        if not hwnd or not U.IsWindow(hwnd) or U.GetAncestor(hwnd,2)!=hwnd or not U.IsWindowVisible(hwnd) or U.IsIconic(hwnd):return None
        cloaked=w.DWORD()
        if D.DwmGetWindowAttribute(hwnd,14,ctypes.byref(cloaked),ctypes.sizeof(cloaked))!=0 or cloaked.value:return None
        pid=w.DWORD();tid=U.GetWindowThreadProcessId(hwnd,ctypes.byref(pid))
        if not tid or not pid.value:return None
        handle=K.OpenProcess(0x1000,False,pid.value)
        if not handle:return None
        try:
            times=[w.FILETIME() for _ in range(4)]
            if not K.GetProcessTimes(handle,*map(ctypes.byref,times)):return None
            n=w.DWORD(32768);buffer=ctypes.create_unicode_buffer(n.value)
            if not K.QueryFullProcessImageNameW(handle,0,buffer,ctypes.byref(n)):return None
            birth=(times[0].dwHighDateTime<<32)|times[0].dwLowDateTime
            # Confirm HWND->PID/TID again around process query.
            pid2=w.DWORD()
            if U.GetWindowThreadProcessId(hwnd,ctypes.byref(pid2))!=tid or pid2.value!=pid.value:return None
            secure,same_user,privileged=security(handle)
            cls=ctypes.create_unicode_buffer(256)
            if not U.GetClassNameW(hwnd,cls,256):return None
            r=w.RECT();normal=bool(U.GetWindowRect(hwnd,ctypes.byref(r))) and r.right-r.left>1 and r.bottom-r.top>1 and not bool(getlong(hwnd,-20)&0x80)
            affinity=w.DWORD()
            if U.GetWindowDisplayAffinity(hwnd,ctypes.byref(affinity)) and affinity.value:return None
            if not eligible(hwnd=int(hwnd),pid=pid.value,own_pid=os.getpid(),fixture_hwnd=fixture_ref[0],
                visible=True,minimized=False,cloaked=False,top_level=True,
                shell=hwnd in (U.GetDesktopWindow(),U.GetShellWindow()),normal=normal,
                secure=secure,same_user=same_user,privileged=privileged,exe=buffer.value,
                cls=cls.value,title=title(hwnd)):return None
            return Identity(int(hwnd),pid.value,int(tid),birth,buffer.value.casefold())
        finally:K.CloseHandle(handle)
    return U,probe,title

def _panel(coordinator,instance):
    if sys.platform!="win32":
        print("OMITIDO: Windows obligatorio; no captura ni selección iniciada.");return 2
    try:
        import tkinter as tk
        from windows_capture import WindowsCapture
        import cv2
    except ImportError as e:
        print("Dependencia ausente; nada instalado:",e.name);return 2
    if "window_hwnd" not in inspect.signature(WindowsCapture).parameters:
        print("Backend sin HWND exacto; se bloquea.");return 2
    fixture_ref=[None]
    U,probe,title=win_api(fixture_ref)
    root=tk.Tk();root.title("BlueSalamanca | Vision")
    root.configure(bg="#171c24")
    root.minsize(380,220)
    root.resizable(True,True)
    fixture=None;fixture_hwnd=None;selected_title=None
    state=tk.StringVar(value="Sin compartir")
    details=tk.StringVar(value="Elige la ventana que deseas compartir.")
    seconds=tk.StringVar(value="")
    gate=Selection(probe);cache=Latest()
    cache.source="WGC selected HWND; callback arrival"
    folder=None;session=None;announcement=None;started=False;closing=False;reason=[];native={};done=threading.Event();restart=False;quit_requested=False
    bg="#171c24";fg="#edf2f7";muted="#a7b4c5";panel="#242d39"
    def label(parent,**kw):
        return tk.Label(parent,bg=bg,fg=fg,font=("Segoe UI",10),**kw)
    def button(parent,**kw):
        return tk.Button(parent,bg=panel,fg=fg,activebackground="#394b60",activeforeground=fg,
                         disabledforeground="#788697",font=("Segoe UI",10),relief="flat",bd=0,padx=10,pady=6,**kw)
    header=tk.Frame(root,bg=bg);header.pack(fill="x",padx=14,pady=(12,4))
    tk.Label(header,text="VISION",bg=bg,fg="#77b9ff",font=("Segoe UI",11,"bold")).pack(side="left")
    tk.Label(header,text="BlueSalamanca",bg=bg,fg=muted,font=("Segoe UI",9)).pack(side="right")
    tk.Label(root,textvariable=state,bg=bg,fg=fg,wraplength=340,font=("Segoe UI",11,"bold"),justify="left").pack(fill="x",padx=14,pady=(6,1))
    tk.Label(root,textvariable=details,bg=bg,fg=muted,wraplength=340,justify="left",font=("Segoe UI",9)).pack(fill="x",padx=14,pady=(1,7))
    duration_row=tk.Frame(root,bg=bg);duration_row.pack(fill="x",padx=14)
    label(duration_row,text="Duración opcional (s)").pack(side="left")
    entry=tk.Entry(duration_row,textvariable=seconds,width=8,bg=panel,fg=fg,insertbackground=fg,relief="flat",disabledbackground=panel,disabledforeground=muted);entry.pack(side="right")
    tk.Label(root,text="Vacío = hasta detener",bg=bg,fg=muted,font=("Segoe UI",8)).pack(anchor="w",padx=14,pady=(0,4))
    observation=tk.StringVar(value="Sin sesión activa.")
    pathvar=tk.StringVar(value="")
    preview=tk.Label(root,bg=bg);preview.image=None
    preview_visible=tk.BooleanVar(value=False)
    def toggle_preview():
        if preview_visible.get():preview.pack(padx=12,pady=4,before=footer)
        else:preview.configure(image="");preview.image=None;preview.pack_forget()
    footer=tk.Frame(root,bg=bg)
    tk.Checkbutton(footer,text="Vista previa",variable=preview_visible,command=toggle_preview,
                   bg=bg,fg=muted,selectcolor=panel,activebackground=bg,activeforeground=fg,
                   font=("Segoe UI",9)).pack(side="left")
    tk.Label(footer,textvariable=observation,bg=bg,fg=muted,wraplength=225,justify="right",font=("Segoe UI",8)).pack(side="right")
    def choose(hwnd,own=False):
        nonlocal selected_title
        if started or closing:return
        try:
            ident=gate.choose(int(hwnd or 0))
            exe=Path(ident.image).name
            if own:
                if ident.pid!=os.getpid() or ident.hwnd!=fixture_hwnd:raise ValueError("fixture no coincide")
            elif ident.pid==os.getpid():raise ValueError("ventana propia no permitida")
            selected_title=title(ident.hwnd)
            details.set(f"{selected_title} | {exe}")
            state.set("Ventana elegida. Pulsa Compartir para confirmar.")
            start_button.configure(state="normal")
        except Exception as e:
            gate.selected=None;start_button.configure(state="disabled")
            details.set("Sin selección.");state.set(str(e))
    def own():
        nonlocal fixture,fixture_hwnd
        if started or closing:return
        if fixture is None or not fixture.winfo_exists():
            fixture=tk.Toplevel(root);fixture.title("Fixture sintético - BlueSalamanca")
            label=tk.Label(fixture);label.pack()
            def redraw():
                if not label.winfo_exists() or gate.revoked.is_set():return
                label.image=tk.PhotoImage(data=base64.b64encode(png_code()).decode("ascii"))
                label.configure(image=label.image);label.after(900,redraw)
            redraw()
            fixture.update_idletasks();fixture_hwnd=U.GetAncestor(fixture.winfo_id(),2);fixture_ref[0]=fixture_hwnd
        choose(fixture_hwnd,True)
    def pick():
        if started or closing:return
        start_button.configure(state="disabled");gate.selected=None
        stop_button.configure(state="normal")
        pick_button.configure(state="disabled");fixture_button.configure(state="disabled")
        state.set("Enfoca la ventana en 5 segundos.")
        def finish():
            if closing:return
            choose(U.GetForegroundWindow())
            root.bell()
            pick_button.configure(state="normal");fixture_button.configure(state="normal")
        root.after(5000,finish)
    def revoke(why):
        if not reason:reason.append(why)
        gate.revoke()
        if coordinator is not None:coordinator.revoke()
        if session is not None:
            try:
                # Existence is the revocation signal; avoid atomic replacement of STOP.
                session.stopped.set();cache.stop()
                (folder/"STOP").touch(exist_ok=True)
            except OSError as e:
                print("STOP: no se pudo marcar disco:",type(e).__name__,flush=True)
        if announcement is not None:
            try:announcement.revoke()
            except (OSError,ValueError):pass
    def timeout():
        print("STOP: backend no confirmó cierre; termina solo este proceso.",flush=True);os._exit(3)
    def shutdown():
        # Native initialization can block; start timeout before waiting for control.
        if not done.wait(3):timeout();return
        control=native.get("control")
        if control is None:
            # Initialization failed; no control to confirm (process exit).
            print("STOP: no se obtuvo control WGC; no se afirma cierre nativo.",flush=True)
        else:
            stop=NativeStop(control,3.,timeout);stop.start()
            if not stop.confirmed.wait(3.2):timeout();return
            print("STOP: backend confirmó fin de hilo.",flush=True)
        clean=False
        try:
            session.stop()
            clean=(folder/"STOP").exists() and not (folder/"latest.png").exists() and not (folder/"latest.json").exists()
        except OSError as e:print("STOP: limpieza pendiente:",type(e).__name__,flush=True)
        native["clean"]=clean and control is not None
        native["ended"]=True
    def close(why="STOP usuario"):
        nonlocal closing
        if closing:return
        closing=True;revoke(why)
        preview.configure(image="");preview.image=None
        observation.set("Observación: STOP; imagen descartada.")
        state.set("STOP: sesión revocada. Esperando cierre del backend.")
        for b in (start_button,pick_button,fixture_button):b.configure(state="disabled")
        stop_button.configure(state="disabled")
        if not started:root.destroy();return
        threading.Thread(target=shutdown,daemon=True).start()
        def finish():
            if native.get("ended"):
                state.set("Detenido · "+(reason[0] if reason else "STOP"))
                pathvar.set("");details.set("Ninguna ventana compartida.")
                if fixture is not None and fixture.winfo_exists():fixture.destroy()
                if quit_requested:root.destroy()
                elif native.get("clean"):restart_button.configure(state="normal")
                else:state.set("Detenido; cierre/limpieza no confirmados. Cerrá el panel.")
            else:root.after(50,finish)
        finish()
    def start():
        nonlocal started,folder,session,announcement
        if started or closing:return
        try:
            duration=float(seconds.get()) if seconds.get().strip() else None
            if duration is not None and (not math.isfinite(duration) or duration<=0):raise ValueError("duración finita positiva")
            duration_text="hasta STOP" if duration is None else f"{duration:g} s"
            if gate.selected is None:raise ValueError("seleccioná ventana")
            if title(gate.selected.hwnd)!=selected_title:
                gate.selected=None;start_button.configure(state="disabled")
                raise ValueError("El título cambió: elegí la ventana nuevamente.")
            gate.start(duration)
            from sesion_activa import Announcement
            announcement=Announcement(instance,gate)
            folder=announcement.folder
            session=Session(folder,cache);started=True
            if coordinator is not None:coordinator.bind(folder,gate.allowed)
        except Exception as e:
            state.set(str(e));
            if started:close("error integracion")
            return
        state.set(f"Captura local autorizada · {duration_text} · STOP disponible")
        pathvar.set(str(folder/"latest.png"))
        for b in (start_button,pick_button,fixture_button):b.configure(state="disabled")
        entry.configure(state="disabled");stop_button.configure(state="normal")
        print("SESION EXACTA:",folder,flush=True)
        print("IMAGEN DIRECTA:",folder/"latest.png",flush=True)
        pendiente=Pendiente()
        def backend():
            try:
                if not gate.allowed() or (folder/"STOP").exists():return
                cap=WindowsCapture(cursor_capture=False,draw_border=None,secondary_window=None,
                                   minimum_update_interval=None,window_hwnd=gate.selected.hwnd)
                native["capture"]=cap
                @cap.event
                def on_frame_arrived(frame,capture_control):
                    if not gate.allowed():revoke("identidad o duración inválida");return
                    try:pendiente.poner(frame.frame_buffer.copy(),time.monotonic())
                    except Exception as e:revoke(f"error frame {type(e).__name__}")
                @cap.event
                def on_closed():revoke("WGC cerró la ventana elegida")
                if start_native(gate,cap,native,lambda:(folder/"STOP").exists(),revoke):native["ready"]=True
            except Exception as e:
                print("WGC no iniciado:",type(e).__name__,flush=True);revoke("error de backend")
            finally:done.set()
        def publish():
            seq=0;last_heartbeat=0.
            while gate.allowed() and not (folder/"STOP").exists():
                if native.get("ready") and time.monotonic()-last_heartbeat>=.5:
                    try:
                        if not announcement.renew():break
                        last_heartbeat=time.monotonic()
                    except PermissionError as e:
                        if getattr(e,"winerror",None) not in (5,32,33):break
                        print("Anuncio ocupado, reintento",flush=True)
                    except Exception as e:
                        print("Anuncio local no disponible:",type(e).__name__,flush=True);break
                item=pendiente.tomar(time.monotonic())
                if item is not None:
                    try:
                        png=codificar(cv2,item[0])
                        if gate.allowed() and not (folder/"STOP").exists():cache.offer(png,received_at=item[1])
                    except Exception as e:revoke(f"error frame {type(e).__name__}");break
                pair=cache.get(86400)  # reintenta aunque supere 3 s; conserva su edad real
                if pair and pair[1]["seq"]!=seq and gate.allowed():
                    try:
                        if not session.publish(pair):break
                        seq=pair[1]["seq"];print("FRAME",seq,"edad ms",pair[1]["age_ms"],flush=True)
                    except PermissionError as e:
                        if getattr(e,"winerror",None) not in (5,32,33):break
                    except OSError:break
                time.sleep(.05)
            revoke("ventana cerrada/oculta/minimizada, duración, STOP o error")
        threading.Thread(target=backend,daemon=True).start()
        threading.Thread(target=publish,daemon=True).start()
        shown=[None]
        def tick():
            if gate.revoked.is_set():close(reason[0] if reason else "STOP");return
            if coordinator is not None:
                try:
                    coordinator.observe()
                    f=coordinator.current()
                    if f is None:
                        if shown[0] is not None:preview.configure(image="");preview.image=None
                        shown[0]=None
                        observation.set("Observación: sin imagen nueva y fresca; no implica pantalla quieta.")
                    else:
                        if preview_visible.get() and (shown[0]!=f.seq or preview.image is None):
                            img=tk.PhotoImage(data=base64.b64encode(f.png).decode("ascii"))
                            factor=max(1,math.ceil(max(img.width()/320,img.height()/180)))
                            if factor>1:img=img.subsample(factor,factor)
                            # Consent + age check after decoding, before UI receives pixels.
                            current=coordinator.current()
                            if current is not None and current.seq==f.seq:
                                preview.image=img;preview.configure(image=img);shown[0]=f.seq
                        observation.set(f"Coordinador: cuadro #{f.seq} verificado; edad {round((time.time()-f.captured_utc)*1000)} ms. Vista local.")
                    if coordinator.revoked:close("sesión revocada");return
                except Exception as e:
                    print("Observación rechazada:",type(e).__name__,flush=True);close("observación revocada");return
            root.after(100,tick)
        tick()
    buttons=tk.Frame(root,bg=bg);buttons.pack(fill="x",padx=14,pady=(6,4))
    pick_button=button(buttons,text="Elegir ventana",command=pick);pick_button.pack(side="left",fill="x",expand=True,padx=(0,4))
    fixture_button=button(buttons,text="Prueba interna",command=own)
    # Retain synthetic fixture internally for lab diagnostics, not a default control.
    start_button=button(buttons,text="Compartir",state="disabled",command=start);start_button.pack(side="left",fill="x",expand=True,padx=(4,0))
    controls=tk.Frame(root,bg=bg);controls.pack(fill="x",padx=14,pady=(0,4))
    stop_button=button(controls,text="Detener",command=close,state="disabled");stop_button.configure(bg="#742f3a",activebackground="#9b4050");stop_button.pack(side="left",fill="x",expand=True,padx=(0,4))
    def new_session():
        nonlocal restart
        if native.get("ended") and native.get("clean"):
            restart=True;root.destroy()
    restart_button=button(controls,text="Nueva sesión",command=new_session,state="disabled");restart_button.pack(side="left",fill="x",expand=True,padx=(4,0))
    footer.pack(fill="x",padx=14,pady=(4,8))
    def close_window():
        nonlocal quit_requested
        quit_requested=True
        if closing and native.get("ended"):root.destroy()
        elif not closing:close()
    root.protocol("WM_DELETE_WINDOW",close_window)
    root.mainloop();return 4 if restart else 0
def main(coordinator=None):
    if sys.platform!="win32":
        print("OMITIDO: Windows obligatorio; no captura ni selección iniciada.");return 2
    from sesion_activa import ROOT,Instance
    from lector import Stopped
    try:
        with Instance(ROOT) as instance:return _panel(coordinator,instance)
    except Stopped as e:
        print(str(e),flush=True);return 2
if __name__=="__main__":raise SystemExit(main())
