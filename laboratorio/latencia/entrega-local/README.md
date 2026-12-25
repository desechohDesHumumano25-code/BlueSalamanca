# BlueSalamanca V2 — banco de entrega local, aislado

**Decisión que informa:** probar el reemplazo de un sondeo periódico por notificación de disponibilidad, manteniendo la misma validación. No es un parche de BlueSalamanca ni reemplaza su Bridge. No capta imágenes, lee archivos del usuario ni automatiza acciones de escritorio. No instala servicios ni queda observando tras la corrida.

## Reproducir en una máquina Linux de pruebas
Solo Python 3 con biblioteca estándar y soporte POSIX fork; no requiere red ni dependencias. Usar el Python normal, no -O. Ejecutar desde el directorio descomprimido:

    python3 -B ipc_bench.py --test
    python3 -B ipc_bench.py > mi_resultado.json

La segunda orden tarda unos 32 segundos. results.json es la ejecución real del entorno cloud; tests.txt es la salida verificada (5 métodos). Cada fila de events contiene [ID, valor, nanosegundos hasta aceptación]. No ejecutar este banco como servicio o contra una ventana real.

## Método
Un proceso genera eventos sintéticos; un hijo persistente por tanda recibe por pipe local, con otro pipe dedicado al STOP. Cada semilla fija 400 llegadas sorteadas sobre 4 segundos; se reproduce la misma traza planificada con ambos receptores y se alterna cuál va primero (AB/BA/AB/BA, cuatro semillas). CPU y carga de la nube pueden cambiar el instante de emisión real. El emisor toma monotonic_ns inmediatamente antes de serializar el dato; el receptor mide hasta aceptarlo en memoria. Por eso se incluye serialización, espera de IPC, planificación, lectura y guardas, no la latencia completa de una aplicación. No hay espera fija para simular que la UI está lista. La espera del emisor solo reproduce el patrón de llegadas.

Mismo transporte, lote máx. 256, orden FIFO, datos JSON, destino sintético exacto, generación, ID, valor y reloj monótono compartido por host. El coste de retener una sesión, CPU del emisor y consumo del receptor se presentan por separado. Solo varía cómo se espera el dato: temporizador de 250 ms o despertar al estar el pipe listo. Ambos despiertan de inmediato si el pipe de STOP señala disponibilidad; ambos comprueban STOP antes y durante el lote. Las pruebas controlan exceso de TTL, timestamp futuro, destino/época incorrectos, IDs repetidos/alterados, límite, cierre por inactividad/TTL y STOP antes de nuevas entregas. Criterio de aceptación de cada tanda: exactamente 400 IDs y valores en orden, sin rechazos. No se descartaron muestras.

## Resultado observado: 3.12.16, Linux-6.18.64-x86_64-with-glibc2.41
| Método | n | p50 ms | p95 ms | p99 ms | CPU receptor ms | CPU emisor ms | pared receptor s | pico RSS receptor MiB¹ | retornos de espera |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Sondeo 250 ms | 1600 | 126.993342 | 238.372984 | 245.950725 | 43.7098 | 116.2597 | 16.007 | 9.457 | 64 |
| Por disponibilidad | 1600 | 0.10076 | 0.242901 | 0.582106 | 141.8846 | 117.2515 | 15.976 | 9.414 | 1570 |

Percentiles por rango más próximo, agrupados por método. ¹ Máximo de ru_maxrss del hijo Linux en las cuatro tandas; incluye intérprete y páginas compartidas tras fork, no memoria privada incremental. CPU es tiempo de proceso (no hilos activos de todo el equipo); no incluye arranque/teardown. No hay medición de batería. El p95 cae en esta carga, al coste de más despertares y más CPU: de aprox. 0,27 % a 0,89 % de un núcleo en el receptor. El total de tiempo de la sesión es parecido porque imponemos el ritmo del emisor. Son 4 sesiones por variante, no 1.600 máquinas independientes ni una estimación de producción.

## Límites y traslado a V2
Cada sesión tiene TTL absoluto de 8 s, inactividad de 1,25 s y máximo 4096 IDs (nunca se reciclan mientras está abierta). Vigencia del dato: hasta 1000 ms en este ensayo; no prescribe el umbral correcto para Windows. Son números del laboratorio. El destino/época están precargados: este ensayo no autentica el origen ni negocia autorización real. STOP toma efecto al ser observado por el receptor; no deshace un efecto que ya se comprometió. El único efecto es insertar un dato sintético en memoria. No demuestra revocación atómica sobre UI externa ni deduplicación durable tras un crash. Cerrado el proceso se pierde su estado. No extrapolar a Windows, imágenes, red, modelo, handshake, rendimiento en otras tasas o latencia extremo a extremo. No usa MCP/ScreenMCP/UIA/Vercel, y el loop real de PunteroVerde tiene otros pasos.

Una prueba futura **solo si se autoriza por separado** debe aislar primero un tramo real y medir, por ID: sello de captura en origen y edad del dato al consumirlo, estado verificable de ventana/destino (no una pausa fija), aceptación/ejecución/postcondición y vuelta visible al usuario. Conservar control de destino y generación antes y después, no reintentar efectos externos inciertos; registrar latencias y recursos en la instalación objetivo antes de aconsejar una migración.

Fuentes del alcance: auditoría y laboratorio V2.