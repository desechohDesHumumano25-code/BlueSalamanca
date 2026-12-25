# BlueSalamanca V2 — base de baja latencia (borrador medible, 23/12/2026)

## Objetivo / no desviarse
Una sola conversación visible, que pueda mirar una fuente autorizada, escuchar cuando se solicita y actuar por el canal semántico apropiado. El usuario no administra procesos ni menús a cada paso. Optimizar la experiencia completa, no un benchmark de lenguaje aislado. Estado: laboratorio, no producción. Base existente y servicios instalados permanecen intactos.

## Diseño mínimo
- **Coordinador único por sesión autorizada**: no un segundo asistente, ni un servidor nuevo por herramienta. Adaptadores para ScreenMCP (visión), Agent Desktop/Vercel (acciones) y audio existente. Usar canal específico de Blender/navegador cuando sea más directo. Activar y liberar cada capacidad por demanda; no grabar continuamente ni usar polling cuando está inactiva.
- **IPC local por eventos**, una conexión mantenida mientras exista sesión válida. Comparar pipe local y loopback autenticado en Windows real; no imponer otro broker. Señales de estado/listo reemplazan esperas fijas y sondeos de 250 ms. Límite de espera explícito, sin bucles activos; ante estado incierto, fallo visible y no reintento automático de acciones con efectos. Mantener compatibilidad con proveedor, no asumir que soporta notificaciones nuevas.
- **Colas acotadas**: por sesión, máximo una acción con efecto en tránsito; para observaciones, coalescer solicitudes equivalentes, conservar únicamente el último frame vigente y descartar backlog vencido. Audio/visión independientes de acciones; sin multiplexar datos pesados si empeora latencia. No persistir imágenes/audio salvo encargo.
- **Frescura y confianza**: identificador de ventana/proceso/control, edad de frame monotónica y versión de selección; verificar justo antes de actuar, usar recibo semántico de destino/resultado si suficiente, observación independiente cuando haga falta. No confundir dHash igual con texto idéntico ni proceso creado con tarea realizada. Hash del ejecutable verificado al activar; revalidar identidad/archivo si cambia. No habilitar rutas, puertos o comandos genéricos adicionales.
- **STOP sin UI obligatoria**: revocación inmediata de nuevas acciones, descartar pendientes, invalidar época de autorización, cerrar sesiones/recursos. Operación ya entregada no se puede deshacer automáticamente; distinguir entregada, rechazada, incierta. La integración conserva protección del proveedor y no promete cancelación atómica entre proveedores. TTL acotado para sesión inactiva, sin reactivar sin autorización vigente.
- **El estado y los recibos** son mínimos, trazas de latencia sin contenido privado: IDs, etapas, tamaños, métricas, resultado. Sin copiar texto de pantalla ni tokens. No almacenar secretos en repo.

## Medir antes de cambiar
Registrar monotonic timestamps por ID: ingreso, espera, captura y edad, codificación, handshake, IPC, proveedor, ejecución, postcondición, respuesta. Medir p50/p95/p99 y fallos, cold/warm, CPU/RAM/recursos, latencia de STOP y respuesta a cambio de foco. Datos comparables, misma tarea y hardware; sintético cloud solo valida mecanismo, NO tiempo real de Windows ni latencia del modelo.

Baseline documentado por Salamanca: 320 ms espera fija + dos sondeos de 250 ms en componentes históricos; ~570 ms esperado teórico bajo independencia uniforme, no un resultado real. El laboratorio V0.2 también abre/cierra sesión por solicitud y realiza varias llamadas CLI por acción. Medir cada etapa por separado.

## Criterios de aceptación
1. Primero prueba reproducible aislada: mismo conjunto de solicitudes, guardas, recibos y carga; comparar poll/eventos. Registrar colas, duplicados, STOP, fallos y recursos, incluir escenarios inactivos.
2. Siguiente prueba Windows autorizada: Bloc de notas con contenido inventado, una captura fresca y una escritura semántica, verificar postcondición; medir mientras usuario trabaja en otra ventana, evitar interferencia. Luego voz y navegador por etapas. No se instala nada ni se usa el PC durante esta investigación de base.
3. Mejora sostenida y repetida en latencia p95 extremo a extremo, propuesta inicial >=20% si corresponde, sin degradar corrección, consumo, revocación, facilidad de uso o mantenimiento. Un experimento que no mejora se descarta.
4. Solo sustituir lenguaje si el perfil muestra CPU/run-time/arranque como cuello; Python persistente, C/C#/Rust para rutas nativas según perfil, JS donde ya es idóneo. No añadir Rust, Bun, Swift ni un framework por moda.
5. Migrar adaptadores incrementalmente, con rollback al checkpoint anterior y prueba E2E por cambio. No levantar otra mesa ni agregar un asistente.

Referencia: Salamanca — auditoría 1054 mediciones. Este borrador no cambia producción ni reglas de confirmación.
