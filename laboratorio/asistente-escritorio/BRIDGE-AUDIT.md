# Nota de auditoría: la demora del Bridge

**Alcance:** ensayo aislado con transporte y procesos sustituidos por dobles. La instalación en uso no se modificó. Este repositorio no contiene el código del Bridge, datos de conexión, registros de usuario ni el material privado de auditoría.

- La medición «desde crear una tarea hasta que el Dot la recoge» no es lo mismo que «desde el clic hasta que la persona ve una propuesta». Ninguna aísla el tiempo de inferencia.
- En la copia ensayada pasaron **33/33** pruebas de fiabilidad. En **cuatro pares locales**, la mediana para detectar un resultado sintético fue **502,4 ms** con la espera original y **144,4 ms** con la espera experimental. El experimento midió detección local, no el recorrido completo.
- Compartir proyecto puede permitir reutilizar un carril que ya está esperando; no asegura que esté disponible. No se probó una reducción de la latencia del modelo, de la red ni de los tiempos observados en vivo. No hay aquí un parche del Bridge que instalar.

**English:** 33/33 isolated reliability checks passed. In four paired local trials, median synthetic-result detection time fell from 502.4 ms to 144.4 ms with the experimental wait change. No model, network delivery, or live end-to-end request was timed in that comparison. No Bridge source or patch is included.
