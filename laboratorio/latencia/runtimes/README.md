# Auditoría reproducible de runtimes — 23 diciembre 2026

## Alcance

Micromediciones sintéticas en computadora **cloud Linux**, no equipo físico de Sax, ni Windows, ni M4 Max. No se instalaron herramientas ni se modificó producción. Este es un experimento de cargas aisladas, no un benchmark de aplicaciones completas.

Entorno final: Linux 6.18.64, x86_64, glibc 2.41, AMD EPYC 9V45, 9 CPU lógicas visibles por afinidad, aproximadamente 9.73 GiB de memoria visible. Python 3.12.16, Node v24.24.0/V8 13.6.233.17-node.66, GCC 14.2.0 con -O3, OpenSSL 3.5.10. Bun, Rust, Swift, .NET/C# y PowerShell no disponibles; `/usr/bin/go` existente no es compilador Go (`go version` retorna error). No hay resultados de estos lenguajes. La fuente Go opcional adjunta no se compiló ni se probó.

## Repetición (Linux)

Requisitos ya existentes: Python 3.12+, Node 24, GCC con headers y biblioteca libcrypto/OpenSSL, POSIX y /proc. Sin instalaciones de terceros. Ejecutar en una carpeta nueva con estos fuentes:

```sh
python3 bench.py > bench_stdout.json
```

El runner genera dos fixtures determinísticos (JSON de 117308 B, 2000 registros; binario 4194304 B), compila `worker.c` tres veces y el lanzador `cold_probe.c` una vez, y verifica todas las salidas contra un oracle Python independiente. Devuelve `raw_results.json` (1054 muestras), `summary.json`, `bench_stdout.json`. Se puede examinar con `python3 -m json.tool summary.json`. El orden pseudoaleatorio fijo (semilla 20261223) permite comparar runtimes en serie sin ejecutar otro benchmark en paralelo. Los compiladores se registran fuera de tiempos de ejecución.

### Cargas y metodología

- **noop:** solicitud/respuesta exacta de una línea; coste de arrancar el worker (cold) o mandar y recibir una línea por pipe (warm). No simula captura/red/modelo.
- **CPU 100k / 3M:** LCG entero sin signo de 32 bits, estado dependiente de iteración anterior; parseo de N una vez. Python máscara, JS Math.imul/>>>0, C uint32_t. Resultados 694140833, 3644761281. Mide bucle entero puro, no ciencia de datos ni vectores; JS JIT calienta y C compila AOT. No extrapolar a todo programa.
- **JSON:** parseo de todos los registros + suma score/id solo activos; salida 7847358. Python json y JavaScript JSON.parse, que ejecutan buena parte en código nativo del runtime. Cold carga el archivo; warm texto preleído y parseado de nuevo por petición. C se excluye por carecer de parser JSON común en entorno; no se eligió un parser casero desigual.
- **Archivo:** lectura completa 4 MiB y SHA-256 con las bibliotecas criptográficas nativas habituales: hashlib, node:crypto y OpenSSL EVP. El contenido se genera una vez; datos en caché del SO (sin purga, fs_in_blocks=0 en los procesos warm). Mide lectura cached + hash, NO HDD/SSD ni red fría, ni código SHA escrito a mano.
- **spawn:** lanzar exactamente /usr/bin/printf con argumento bridge_ok, capturar stdout y esperar salida. Python subprocess, Node spawnSync, C fork/exec/pipe/wait. No launch por shell. No representa arranque de un agente IA.
- Cold significa proceso recién creado, no cachés hardware/SO vacías. 21 muestras por runtime/carga (357); `cold_probe.c` usa clock_gettime CLOCK_MONOTONIC antes de posix_spawn y al completar lectura/espera, mide wall y wait4 del hijo. El launcher nativo evita que el RSS alto del Python harness contamine el máximo del proceso hijo.
- Warm: un proceso persistente por runtime (otros ociosos), 5 rondas de calentamiento no contabilizadas, 41 solicitudes seriales por carga/runtime agrupadas en bloques de 6 o 7 intercalados determinísticamente (697 muestras). Wall incluye roundtrip por pipe, no procesamiento únicamente. CPU aproximada por delta de /proc/PID/stat incluyendo hijos esperados, promediada; reloj 10ms típico, por eso 0 en cargas pequeñas significa debajo de resolución y no consumo cero. RSS inicial, final y VmHWM tras todo el ensayo, no memoria por solicitud individual. El wait4 de warm desde Python puede inflar máximos muy pequeños; usar VmHWM directo para comparar warm.
- p50 mediana, p95 rango más cercano (ceil(.95*N)), milisegundos. Descriptivos de una sola máquina y corrida, no intervalos de confianza. CPU puede superar wall para runtimes multihilo. Cloud compartida, variabilidad de asignación, frecuencia, GC, JIT, SO; no se ajustó afinidad por núcleo ni frecuencia. Para validación de decisión, repetir 3-5 corridas antes de migrar.

## Resultado en la corrida final

### Cold, proceso nuevo
| Carga (p50 / p95 ms) | Python | Node | C |
|---|---:|---:|---:|
| noop | 34.729 / 52.210 | 69.254 / 90.356 | 2.269 / 5.026 |
| cpu 100000 | 39.921 / 53.928 | 67.962 / 128.890 | 2.576 / 3.165 |
| cpu 3000000 | 231.962 / 257.538 | 74.719 / 127.531 | 6.059 / 8.992 |
| json | 36.706 / 69.049 | 66.314 / 78.900 | N/A |
| file | 38.763 / 52.973 | 73.474 / 107.637 | 7.457 / 13.965 |
| spawn | 35.419 / 56.428 | 69.504 / 86.102 | 3.255 / 7.005 |

### Warm, proceso persistente
| Carga (p50 / p95 ms) | Python | Node | C |
|---|---:|---:|---:|
| noop | 0.019 / 0.120 | 0.033 / 0.318 | 0.015 / 0.084 |
| cpu 100000 | 6.602 / 8.764 | 0.184 / 1.077 | 0.130 / 0.243 |
| cpu 3000000 | 192.497 / 235.857 | 3.510 / 4.986 | 3.339 / 4.519 |
| json | 0.841 / 1.123 | 0.617 / 2.091 | N/A |
| file | 2.719 / 4.478 | 4.636 / 12.797 | 2.619 / 3.361 |
| spawn | 1.107 / 2.210 | 2.159 / 4.370 | 1.113 / 2.408 |

### CPU/RSS cold (medianas)

| Carga | Python CPU ms / MiB | Node CPU ms / MiB | C CPU ms / MiB |
|---|---:|---:|---:|
| noop | 34.64 / 10.8 | 76.21 / 37.8 | 2.22 / 2.2 |
| cpu 100000 | 39.73 / 10.8 | 79.84 / 42.4 | 2.49 / 2.2 |
| cpu 3000000 | 231.37 / 10.8 | 83.99 / 42.4 | 5.93 / 2.2 |
| json | 36.61 / 11.5 | 73.17 / 38.1 | N/A |
| file | 38.50 / 14.6 | 82.22 / 41.8 | 7.25 / 7.1 |
| spawn | 35.41 / 10.8 | 76.90 / 37.8 | 3.25 / 2.2 |

### Memoria, CPU y arranque del servidor persistente

| Runtime | Ready ms (1 muestra) | RSS inicial MiB | RSS final MiB | VmHWM MiB | CPU media ms para 3M |
|---|---:|---:|---:|---:|---:|
| python | 27.90 | 10.9 | 15.6 | 15.6 | 197.805 |
| node | 58.58 | 38.5 | 57.1 | 104.3 | 3.415 |
| c | 2.42 | 2.2 | 7.3 | 7.3 | 3.659 |

Compilación/link C (tres veces, fuera de runtime): 172.05 ms, 172.07 ms, 203.28 ms. Tamaño ejecutable 17440 B en este entorno, más biblioteca dinámica. No incluye instalación. Node/Python no tienen build AOT explícito aquí; su carga de runtime, parseo y compilación/optimización JIT se incluyen en las mediciones correspondientes.

## Interpretación

- C reduce arranque y huella de memoria de un pequeño ejecutable repetitivo. En 3M iteraciones puras y persistentes, Node y C son cercanos (~3.5 y 3.3 ms) y Python puro tarda ~192 ms (>50×). No demuestra que toda la app Node sea más rápida, ni que C/Rust deban reemplazarla.
- En JSON warm Node tiene una mediana 0.617 vs 0.841 ms de Python (diferencia de 0.224 ms), pero p95 es mayor. En un puente que espera al modelo o UI no se justifica migrar de lenguaje por esta diferencia sin traza real. Convertir a worker persistente elimina el arranque repetido.
- SHA-256 4 MiB cached con bibliotecas nativas: Python y C tienen mediana ~2.7/2.6ms. Node resultó más lento en esta corrida. Python puede ser suficiente cuando la tarea pesada se ejecuta en código nativo. Comparar bibliotecas, formato y copias antes de reescritura.
- Arranque cold de worker: C ~2.3 ms, Python ~35 ms, Node ~69 ms para este código, incluidas importaciones/loader. Es importante para scripts pequeños lanzados una y otra vez, no para servicios de larga vida. C compilation/link mediana ~172 ms; incluso el cálculo de amortización para este binario sería específico a estos programas y máquinas.
- Spawn warm Python/C ~1.1ms, Node ~2.2ms. Eliminar procesos innecesarios podría tener más efecto que cambiar la sintaxis. Un modelo remoto de cientos de ms/segundos no se beneficia necesariamente de esto.
- Node tuvo un pico de RSS ~104 MiB luego de leer repetidamente buffers de 4MiB, versus ~15.6 y ~7.3 MiB de Python/C; la memoria final Node fue menor (~57 MiB). No acredita fuga de memoria: el GC y reutilización de buffers importan, requiere pruebas largas y profiles.
- No hay medición de Bun, Rust, Swift, C#, PowerShell ni Windows. No usar estas cifras para atribuirles un ganador.

## Revalidación Windows (pendiente de permiso, sin ejecutar aquí)

Tras autorización futura, usar el mismo generador de fixtures, semilla, algoritmo y checksums. Cambiar solo el adaptador POSIX de procesos y métricas a API Windows, no instalar nada por defecto:
1. Registrar CPU y plan energético, build de Windows, arquitectura, versiones/release del runtime/compilador. Incluir Python/Node/Bun/Rust/Swift/C/C#/PowerShell únicamente si ya existen y sirven a una carga real.
2. Medir process-new desde `CreateProcess` hasta lectura de salida/exit, con temporizador monotónico, pico de memoria y tiempos CPU de proceso/descendientes; worker persistente por pipe con cronómetro del mismo host. Un pequeño hijo de referencia idéntico para cada runtime (en vez de /usr/bin/printf). Comparar algoritmo equivalente y salida byte a byte. No sustituir herramientas nativas sin documentar diferencia de implementación.
3. Medir builds de C/Rust/Swift/C# en release optimizado por separado de cold/warm, y registrar también latencia de recompilar tras un cambio de un archivo si interesa al flujo de desarrollo. Separar C# JIT, ReadyToRun o NativeAOT si presentes; Bun y Node manteniendo API equivalente. En PowerShell no mezclar arranque de perfil/GUI con script puro.
4. Ejecutar cada carga al menos 3-5 corridas, intercaladas, con ambiente quieto; observar p50/p95, bytes, CPU, RSS/working set y consumo de procesos secundarios. Comparar contra carga real de cada proyecto (tiempos por etapa, errores y cancelación), no extrapolar M4 Max ni Linux.
5. Conservar implementación vigente y evidencia. Solo sugerir una migración si el cuello de botella medido lo amerita y la candidata preserva comportamiento, latencia, estabilidad, mantenibilidad y costo de distribución.

## Verificación de artefactos

Los datos sintéticos se regeneran de manera determinista; los binarios compilados no se incluyen. Este documento acompaña los datos del benchmark, no una aplicación de producción.
