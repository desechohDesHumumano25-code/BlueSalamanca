"""Idioma (español o inglés) y modo (noche o día) de todo el programa. La primera vez: el idioma de Windows y modo noche."""
import ctypes, json

NOCHE = dict(FONDO="#171c24", CAJA="#242d39", TEXTO="#edf2f7", TENUE="#a7b4c5", AZUL="#77b9ff", VERDE="#5fd38d", AMBAR="#f2b84b", ROJO="#a53a4a", FALLO="#a53a4a", MARINO="#2f5d8c",
             BORDE="#3a4656", ACTIVO="#394b60", APAGADO="#8594a8", TIRADOR="#5b6d84", VISOR="#0e1218", AVISO_F="#4a3a17", AVISO_B="#6b5420")
DIA = dict(FONDO="#f4f6f9", CAJA="#e1e7ee", TEXTO="#16202b", TENUE="#4d5b6c", AZUL="#2f7fd0", VERDE="#177a41", AMBAR="#8f5400", ROJO="#f0a0a8", FALLO="#c62f41", MARINO="#b4d3f3",
           BORDE="#9aa9ba", ACTIVO="#cbd6e2", APAGADO="#6f7d8e", TIRADOR="#8fa1b5", VISOR="#d5dde6", AVISO_F="#fbe9c0", AVISO_B="#f0cf85")
idioma, modo = "es", "Noche"


def poner(aj):
    """Aplica lo elegido en Ajustes; si falta o no vale, pone lo de la primera vez."""
    global idioma, modo
    if aj.get("idioma") not in ("es", "en"):
        aj["idioma"] = "es" if ctypes.windll.kernel32.GetUserDefaultUILanguage() & 0x3ff == 10 else "en"
    if aj.get("modo") not in ("Noche", "Día"):
        aj["modo"] = "Noche"
    idioma, modo = aj["idioma"], aj["modo"]


def leer(archivo):
    """Para lo que se abre aparte del panel."""
    try:
        aj = json.loads(archivo.read_text(encoding="utf-8")); aj = aj if isinstance(aj, dict) else {}
    except (OSError, ValueError):
        aj = {}
    poner(aj)


def colores():
    return DIA if modo == "Día" else NOCHE


def T(t):
    return EN.get(t, t) if idioma == "en" else t


EN = {
    # panel
    "No pude cargar la visión. El detalle está en datos\\registro.txt": "Couldn't load vision. Details are in datos\\registro.txt",
    "No pude encender la visión. El detalle está en datos\\registro.txt": "Couldn't start vision. Details are in datos\\registro.txt",
    "Cambio de ventana": "Window changed", "Vuelve a elegir la ventana.": "Pick the window again.",
    "Esa ventana ya no está disponible. Elige otra.": "That window is no longer available. Pick another one.",
    "Esa ventana cambió. Vuelve a elegirla.": "That window changed. Pick it again.",
    "Detenido": "Stopped", "Cerrado": "Closed",
    "Instrucciones copiadas: pégalas en el chat de {} con Ctrl + V y envíalas.": "Instructions copied: paste them into {}'s chat with Ctrl + V and send them.",
    "No pude abrir las láminas.": "Couldn't open the video sheets.",
    "Ajustes": "Settings", "Volver": "Back", "Compartir también esta pestaña": "Share this tab too", "Chat": "Chat", "Cerrar chat": "Close chat",
    "Compartir ventana": "Share window", "Cambiar ventana": "Change window", "No oír": "Mute", "Volver a oír": "Unmute", "Detener": "Stop",
    "Láminas de vídeo": "Video sheets", "Última respuesta": "Last answer", "Primera vez: copiar instrucciones para {}": "First time: copy instructions for {}",
    "¿Qué puede ver {}?": "What can {} see?", "Compartir": "Share", "Actualizar": "Refresh",
    "Modo día": "Day mode", "Modo noche": "Night mode",
    "Burbuja": "Bubble", "Imagen y sonido": "Image and sound", "General": "General",
    "Mostrar lo que contesta {} en una burbuja": "Show {}'s answers in a bubble", "Letra": "Text size", "Transparencia": "Transparency",
    "Color": "Color", "Oscuro": "Dark", "Claro": "Light", "Azul": "Blue", "Contraste": "Contrast",
    "Cuánto se queda": "How long it stays", "Poco": "Short", "Normal": "Normal", "Mucho": "Long", "Hasta cerrarla": "Until closed",
    "Traspasar: los clics pasan a lo de atrás": "Click-through: clicks reach what's behind", "Ver cómo queda": "Preview",
    "Arrástrala para moverla y estírala desde su esquina.": "Drag it to move it; pull its corner to resize it.",
    "Abrir el chat al empezar": "Open the chat at startup",
    "Traspasar, en la barra del chat, deja que los clics pasen a lo de atrás. La barra sigue respondiendo.": "Click-through, on the chat bar, lets clicks reach what's behind. The bar still responds.",
    "Oír también el sonido de lo que comparto": "Also hear the sound of what I share",
    "Pausar si cambio de pestaña en el navegador": "Pause if I switch browser tabs",
    "Nombre de tu Dot": "Your Dot's name", "Tamaño de esta ventana": "Size of this window", "Chico": "Small", "Grande": "Large", "Más grande": "Larger",
    "Copiar instrucciones para {}": "Copy instructions for {}", "Volver a los ajustes de fábrica": "Restore default settings", "¿Seguro? Toca otra vez": "Sure? Click again",
    "Sigo aquí. Un clic me abre; el botón derecho tiene más opciones. Si no ves el icono, está en la flechita junto al reloj.": "I'm still here. Click to open me; right-click for more options. If you can't see the icon, look behind the arrow next to the clock.",
    "Windows no dejó poner el icono, así que me quedo a la vista.": "Windows didn't allow the icon, so I'm staying visible.",
    "Abrir BlueSalamanca": "Open BlueSalamanca", "Cerrar todo": "Close everything",
    "Hola, soy {}. Así se verán mis respuestas. Muéveme, estírame desde la esquina o cambia mi letra con A+ y A−.": "Hi, I'm {}. This is how my answers will look. Move me, resize me from the corner or change my text size with A+ and A−.",
    "Preparando la visión, un momento...": "Getting vision ready, one moment...",
    "Solo verá la que elijas. Las minimizadas no salen: ábrelas antes.": "Only the one you pick will be seen. Minimized windows aren't listed: open them first.",
    "Cerrando y borrando lo que se vio y oyó...": "Closing and deleting what was seen and heard...", "Cerrando": "Closing",
    "Deteniendo...": "Stopping...", "Deteniendo": "Stopping", "Abriendo el chat...": "Opening the chat...",
    "{}. {} ya no ve nada.": "{}. {} can't see anything now.", "{} no ve ni oye nada de tu PC.": "{} can't see or hear anything on your PC.",
    "La vista falló. Pulsa Detener y vuelve a compartir.": "Vision failed. Press Stop and share again.", "Falló": "Failed",
    "En pausa: cambiaste de pestaña.": "Paused: you switched tabs.", "En pausa": "Paused", "Conectando con {}": "Connecting to {}", "Conectando": "Connecting",
    "Solo imagen: el sonido está apagado en Ajustes": "Image only: sound is off in Settings", "Ve, pero no oye: lo silenciaste": "Sees but can't hear: you muted it",
    "Solo imagen: esta aplicación no deja oírla": "Image only: this app doesn't allow listening", "Solo imagen: falló el sonido": "Image only: sound failed",
    "Ve. Conectando el sonido...": "Sees. Connecting sound...", "Ve. Ahora no suena nada": "Sees. Nothing is playing now", "Ve y oye": "Sees and hears", "Ve": "Sees",
    " · sin cambios hace {} s": " · no changes for {} s", "«{}» no se comparte. Al volver a la anterior, sigo solo.": "“{}” isn't shared. Go back to the previous tab and I'll resume.",
    "No pudo abrirse. El detalle está en:": "It couldn't open. Details are in:",
    # captura
    "La ventana se cerró o se minimizó": "The window was closed or minimized", "La ventana se cerró": "The window was closed", "No se pudo iniciar": "It couldn't start",
    "Windows no dejó capturar esa ventana": "Windows didn't allow capturing that window", "Error al leer la ventana": "Error reading the window", "sin título": "untitled",
    # chat
    "No encuentro la app ChatGPT de Windows.": "Can't find the ChatGPT app for Windows.", "La app ChatGPT no llegó a abrirse. Prueba otra vez.": "The ChatGPT app didn't open. Try again.",
    "Traspasar": "Click-through", "Traspasando": "Clicking through",
    # láminas
    "Láminas": "Video sheets", "tu Dot": "your Dot", "Elegir vídeo": "Choose video", "Última grabación de OBS": "Latest OBS recording", "Arrastra un vídeo a esta ventana": "Drag a video onto this window",
    "1. Toca un clip": "1. Click a clip", "Inicio": "Start", "Fin": "End", "INICIO": "START", "FIN": "END",
    "Opcional: afina con Inicio y Fin, o arrastra un marco sobre la imagen para quedarte solo con lo que te interesa.": "Optional: fine-tune with Start and End, or drag a frame over the image to keep only the part you want.",
    "Ver el tramo": "Play section", "Parar": "Stop", "Normal (15 por segundo)": "Normal (15 per second)", "Fino (todos los cuadros)": "Fine (every frame)", "Quitar recorte": "Remove crop",
    "2. Sacar láminas": "2. Make sheets", "Copiar pedido otra vez": "Copy request again", "Abrir carpeta": "Open folder", "Hacer todo el vídeo": "Do the whole video",
    "Pon un vídeo en la carpeta del programa o arrástralo aquí.": "Put a video in the program folder or drag it here.",
    "Eso no es un vídeo. Sirven MP4, MKV, MOV, WEBM, AVI y FLV.": "That isn't a video. MP4, MKV, MOV, WEBM, AVI and FLV work.", "No hay vídeos en {}.": "There are no videos in {}.",
    "Elige uno o varios vídeos": "Choose one or more videos", "Vídeos": "Videos", "Todos": "All files", " por segundo": " per second", "este tramo": "this section",
    "Cancelar": "Cancel", "Empezando": "Starting", "Separando en clips": "Splitting into clips", "Sacando láminas": "Making sheets", "Listo": "Done",
    "Cancelado. Puedes marcar Inicio y Fin a mano.": "Cancelled. You can set Start and End by hand.", "Ya estaba hecho": "Already done", "Listo en {} s": "Done in {} s",
    "   casi quieto": "   almost still", "Pedido copiado: pégalo en el chat de {} con Ctrl + V.": "Request copied: paste it into {}'s chat with Ctrl + V.",
    "No pude copiar el pedido: pulsa Copiar pedido otra vez.": "Couldn't copy the request: press Copy request again.",
    "No pude mostrar esa parte del vídeo. Prueba otro punto.": "Couldn't show that part of the video. Try another point.", "   (después, {} más)": "   (then {} more)",
    "No puedo leer ese vídeo. Si OBS lo está grabando todavía, detén la grabación y vuelve a elegirlo.": "Can't read that video. If OBS is still recording it, stop the recording and choose it again.",
    "En ese vídeo no se mueve nada. Revisa el tramo y el recorte.": "Nothing moves in that video. Check the section and the crop.",
    "Windows no me deja guardar la carpeta. Cierra las ventanas que la tengan abierta.": "Windows won't let me save the folder. Close any window that has it open.",
    "demasiadas carpetas con ese nombre": "too many folders with that name",
}
