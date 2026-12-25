# Salamanca Voz Segura V3 — laboratorio de sesión local (2026-12-22)

## Alcance

Corrección aislada del ciclo de vida identificado en SalamancaVozRioplatense/voz.py.
Este paquete **no abre el micrófono, no importa SoundDevice/Sherpa/NumPy,
no carga modelos, no inicia GUI ni sintetiza voz**. Incluye un controlador
reutilizable y pruebas con proveedores sintéticos de Python estándar.

- Baseline original conservado: SHA-256
  7AD0F6F7270EA4A6255AE2BDB1ED03B93E6AEBDC912946AD53F1C0A65EC5A6FC.
- El script Pruebas.cmd usa Python disponible en PATH (no instala nada).
- Abrir.cmd es un alias del laboratorio de pruebas, no abre un micrófono.

## Parche V3 (sobre V2 intacta)

- Baseline V2: voz_segura.py SHA-256
  7303AAB3960721502142C83A30868ACC1AEAAE0944572FD2F12D7095071DCE2C.
- Una fabrica auditada puede lanzar NoResourceAcquired exclusivamente tras
  verificar que su invocacion no deja recursos adquiridos, hilos ni callbacks.
  Es un contrato explicito del proveedor, no una deduccion por tipo generico,
  texto de excepcion o None. El controlador solo lo acepta alrededor de cada
  invocacion de fabrica; nunca durante open/start/read/decode/close.
- El error tipado del decoder no libera el backend previo: se sigue exigiendo
  close y closed positivos. Excepcion generica o dueno invalido mantiene
  ErrorResourceBusy; se conserva cualquier objeto devuelto y no se invoca
  una operacion de cierre de un objeto que incumple el contrato. No hay retry.
  error_stage identifica la primera etapa fallida; la incertidumbre de cierre
  se refleja de forma independiente en resources_closed=False.
- TIMEOUT descarta subtitulos parciales y finales, no equivale a PTT_UP.
- Idle/Cerrado exigen tanto salida de worker como de watchdog. La prueba con
  barreras distingue recibo terminal de la salida efectiva de ambos hilos.
- Se conservan las 29 regresiones V2; se agregan casos sinteticos de fabricas,
  contratos invalidos, timeout de texto y pruebas de salida de hilos.

## Contrato corregido

- Idle -> Opening -> Capturing -> Stopping -> Idle/Cerrado/ErrorResourceBusy.
- Un dueño de recursos por generación monotónica. El token de cierre se mantiene
  asociado hasta que termine el hilo. No se acepta otro start hasta confirmar
  cierre de recursos y salida del worker anterior.
- Las operaciones del backend no se hacen con el lock del controlador tomado.
  Un open/start/read/decode admitido justo antes del corte puede seguir en vuelo:
  se comprueba stop al regresar, se descarta lectura tardía y se cierra antes
  de retornar a Idle. El callback del adapter real debe respetar stop y no
  almacenar ni publicar datos nuevos tras el corte.
- PTT_UP normal finaliza una única vez lo ya admitido, **sólo tras cierre de
  audio verificado**. Cancel/Escape/foco/error/cierre domina al release y
  descarta resultados tardíos. No se drena audio recibido después del corte.
- Un fallo de abort no permite finalización; sólo libera reapertura si close y
  prueba de cierre son positivos. close falso, excepción, prueba negativa o
  worker sin recibo conserva el estado ErrorResourceBusy, el dueño incierto,
  bloquea start y no habilita destruir la UI. No hay reintento automático.
- Un recibo terminal sin salida del hilo nunca basta: reap_locked comprueba
  is_alive antes de publicar Idle, Closed o subtítulo final. El watchdog local
  es independiente de llamadas bloqueadas y se cancela/join al finalizar.
- Cierre de ventana: llamar request_window_close y observar snapshots; destruir
  únicamente con can_destroy=True. No bloquear el hilo UI con wait_worker.

## Pruebas

Ejecutar Pruebas.cmd. El proceso abre únicamente fixtures en memoria.
La aplicación de pruebas instala un audit hook local que deniega escrituras,
red, procesos secundarios e importación de librerías de audio/modelo/GUI. No
es un sandbox del SO ni certifica un driver real. Barreras sincronizan los
casos de apertura, arranque, lectura, decode, cierre y finalización. Se verifica
que no queden hilos worker/timer al terminar.

## Integración futura — pendiente de aprobación independiente

voz_segura.py define los protocolos AudioBackend y Decoder. La futura fábrica
debe devolver un **dueño inactivo** y reservar los recursos reales durante open.
Un adapter SoundDevice debe implementar corte de callback y cola RAM acotada,
cero capturas tras stop, read con timeout acotado, abort y close con prueba de
cierre verificable (sin inventarla). Si una API puede abrir parcialmente antes de
devolver el objeto, debe conservar la referencia para limpiar o declarar cierre
incierto. En la carrera en vuelo, una llamada nativa puede no ser interrumpible;
el controlador conserva Stopping, no anuncia apagado a ciegas. No se ha probado
la capacidad real de abortar o cerrar PortAudio/Windows.

Antes de activar una fabrica real, auditar el contrato NoResourceAcquired
por separado: si no se puede demostrar que una adquisicion parcial fue
liberada, usar excepcion generica y dejar el controlador bloqueado.

El decoder futuro podrá reutilizar el Zipformer rioplatense de la versión
SalamancaVozRioplatense, sherpa-onnx y sus dependencias originales, sin
redistribuir pesos. Primero revisar su adapter con dobles, verificar licencias
y pedir a Sax autorización específica para prueba de micrófono visible.
No TTS, sin datos personales, sin persistencia de capturas.

Este checkpoint no modifica ni sustituye la interfaz previa. Antes de utilizar
hardware real, integrar una UI que mapee PTT_UP a Stop.RELEASE, Escape/salida
del botón/pérdida de foco a cancelación y cierre a request_window_close, con
indicador basado en snapshot. No anunciar micrófono apagado por mera petición.
