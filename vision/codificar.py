"""PNG dentro del limite del lector: si no cabe, reduce a la mitad en vez de cortar la sesion."""
LIMITE=16*1024*1024

def codificar(cv2,img,limite=LIMITE):
    while True:
        ok,enc=cv2.imencode(".png",img)
        if not ok:raise RuntimeError("PNG")
        if enc.size<=limite:return enc.tobytes()
        if min(img.shape[:2])<2:raise RuntimeError("PNG")
        print("PNG sobre el limite: cuadro reducido a la mitad",flush=True)
        img=cv2.resize(img,None,fx=.5,fy=.5,interpolation=cv2.INTER_AREA)
