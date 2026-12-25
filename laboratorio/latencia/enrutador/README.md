# Laboratorio aislado: ruta determinista + caché de observación

**CAMBIABLE:** únicamente este código nuevo, fixtures sintéticos, pruebas y benchmark.
**NO TOCAR:** PC de Sax, archivos privados, producción/main, UI real, proveedores Vercel/UIA/ScreenMCP, detectores de captura/voz existentes, permisos, STOP, revocación, modelos, ejecutables/pesos, o mecanismos de ejecución. Ningún código de terceros copiado; implementación limpia en Python stdlib, a partir del patrón general de ruta exacta e invalidación de Skyfall. Sin dependencias ni llamadas externas.

## Estructura

```
entrada textual explícita + request ID + token/target
              |
              v
guardia viva: lease activa, target, generación, TTL, STOP
              |
              v
gramática exacta: clic en "Etiqueta" (también click / pulsa / presiona)
              |
              v
índice derivado de snapshot (app instancia, window ID, focus ID, generación,
SHA-256 de representación canónica del árbol sintético) → etiqueta exacta y única
              |
              v
segunda guardia idéntica + snapshot mismo objeto + elegibilidad
              |
              v
PROPOSAL_ONLY (executable=false)  |  FALLBACK_NO_ACTION
```

El resultado es un dataclass inerte: nunca se envía ningún comando. Sin API de ejecución, importación de UI, red, capturas, modelo ni adaptador. En esta variante, el texto requiere comillas dobles explícitas y etiqueta exacta sensible a mayúsculas, sin fuzzy/transformación Unicode. Sólo rol button visible/habilitado; duplicados incluso ocultos/inhabilitados → fallback. Negación, preguntas, cláusulas, comandos múltiples, sufijos o coincidencia no exacta → fallback sin acción. Un texto entre comillas que sea una etiqueta real ambigua (ej. botón "Eliminar") NO clasifica la peligrosidad de una acción: incluso una coincidencia exacta produce sólo propuesta, no aprobación. En integración real, intención, alcance, destino, función y autorización deben pasar su propia política y un guard justo antes de ejecución.

El proveedor sintético otorga lease explícita, publica snapshots inmutables y eventos. Cada evento app/focus/value/tree, STOP/revocación o desconocido invalida el índice; app/foco, STOP/revocación, target cambiado o desconocido revocan además la lease. TTL snapshot 1 s; lease máximo 60 s, expiración evaluada y purga al consultar (lazy: sin temporizador en el laboratorio). Una observación malformada del target/generación vigente se descarta y vacía caché. Snapshots viejos, futuros o de otra generación/destino no se aceptan. Publicaciones de contenido distinto en misma generación cambian digest y obligan a reindexar. Los snapshots idénticos pueden reutilizar índice de observación; el tiempo de captura debe volver a verificarse. SHA-256 es de los campos de representación canónica de fixtures, no de píxeles. No se calculan hashes perceptuales ni se afirma frescura de UI fuera del modelo sintético. Lease se comprueba por solicitud, jamás se guarda aprobación o propuesta dentro del índice de caché. IDs consumidos se guardan sin resultado/acción; límite 100000 IDs y tokens (al agotarse, fail closed). Son receptores de entrada interna, no tokens criptográficos ni almacén persistente.

Un lock serializa mutaciones. Se libera entre lookup y emisión y revalida estado/quién es target, lease, TTL y snapshot al volver. Esto prueba carreras antes de **propuesta**, no cancelación de un efecto real ya despachado. Con árboles grandes, lock/índice/hash pueden retrasar STOP mientras se procesa; no se verificó prioridad temporal real. El proveedor de eventos sintético es confiable por construcción: Windows requiere UIA eventos/identidad validada, verificar pérdida de eventos y permisos/revocación, modo fallback y revalidación inmediatamente antes del dispatch. Nada de automatizar clics, cambiar ventanas o inferir seguridad por grammar. No asumir que cache de UI es cache de imágenes: visión real precisa target, edad capture timestamp, invalidación, hash exacto de payload y test independiente. No conservar capturas reales ni autorización entre leases. Dedup real requiere ID/semántica postcondición y no reintentar efecto incierto.

## Reproducir

```bash
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest -v test_router.py
PYTHONDONTWRITEBYTECODE=1 python3 bench.py
```
Linux cloud Python 3.12.16, x86_64; 17 pruebas unittest (incluye 17 entradas de gramática adversarial, duplicados ambigüos, role/visible/enabled, TTL, STOP, revocación, target y hash, generación antigua, 16 threads con mismo ID, carrera con eventos entre fases y STOP desde otro thread). `qa.txt` es la ejecución final. No mide falsos negativos de lenguaje natural; los rechazos conservadores son intencionales. Ningún dispatch real, 0 resultados ejecutables.

Banco de 4.000 muestras válidas con árbol 200 elementos, 100 precalentamientos iniciales, orden frío/caliente intercalado por semilla 2726. Misma entrada y salida/elemento comprobada. Modo frío = índice eliminado inmediatamente antes de `route()`, no proceso/disco frío. Modo caliente = índice listo mediante solicitud previa no medida. `route()` medido con perf_counter_ns desde llamada hasta resultado: parsing, dos guardias, dos locks, dedup, lookup y dataclass; en cold incluye construir índice. No incluye arranque, snapshot serialización/SHA-256 (ya calculado al publicar), captura, refresco/invalidación de proveedor, IPC, red, ejecución UI, LLM, voces ni GPU. Los datos crudos se conservan en raw.csv; percentil nearest-rank p95/p99, mediana convencional p50. No medimos CPU/RSS. 

| Caché índice | n | p50 µs | p95 µs | p99 µs | máximo µs |
|---|---:|---:|---:|---:|---:|
| Cold | 2000 | 18.518 | 47.440 | 118.346 | 2221.734 |
| Warm | 2000 | 3.425 | 4.476 | 24.907 | 283.000 |

Reducción mediana ~5.4× de este componente diminuto; diferencia ~15 µs, irrelevante por sí sola para latencia E2E. Colas/picos máximos no aislados, posible interferencia/scheduling/GC, no atribuimos causa ni eliminamos muestras. Optimización útil es evitar pasar solicitudes inequívocas al modelo cuando el contrato autorizado habilite la ruta, no ahorrar microsegundos del índice. No simulamos inferencia ni cuantificamos ahorro real. No extrapolar Windows, Apple o BlueSalamanca real; bench sólo procesador sintético en memoria y no repite ensayo IPC de Azul.

## Siguiente fase propuesta (no implementada)

1. Instrumentar V2 real con correlation ID para input/observación/edad/render/parse/decisión/ejecución/validación/LLM/latencia total, distinguir ruta instantánea y escalamiento.
2. Adaptar proveedor UIA a target explícito (proceso/start time, HWND, runtimeId) y snapshots, eventos de foco/valor/árbol/cierre + TTL; mantener ScreenMCP para visión. Primero modo lectura sobre ventana fixture autorizada y sin acciones.
3. Evaluar corpus de verbos/labels duplicados, instrucciones negativas, composición, homónimos, locales, roles y cambios entre observación/propuesta; toda ambigüedad/no evidencia/acción de riesgo → fallback seguro. Probar stale events, pérdidas, reinicios, token incorrecto, STOP y carreras. No introducir ejecución hasta validar scope y mecanismo de confirmación.
4. Medir tasas correctas y falsos positivos con fixtures; objetivo 0 acciones propuestas para los negativos, ejecutar únicamente sobre posterior permiso/guardia y verificación de efecto. Determinar si ruta instantánea realmente ahorra tiempo comparando con V2 y si compensa complejidad. No incluir LLM local, nuevo servicio o lenguaje hasta perfilado y autorización.

