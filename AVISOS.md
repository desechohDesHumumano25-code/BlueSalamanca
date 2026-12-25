# Avisos de terceros

El código propio usa la licencia de [LICENSE](LICENSE). Estas piezas son de otras personas y conservan la suya. El instalador las descarga desde su origen; no están copiadas en este repositorio.

## Paquetes de Python

| Paquete | Licencia | Para qué |
|---|---|---|
| sherpa-onnx, sherpa-onnx-core 2.0.4 | Apache-2.0 | voz, detector de voz y sonidos |
| rapidocr 3.10.1 | Apache-2.0 | leer texto de la pantalla |
| onnxruntime 1.29.0 | MIT | motor de rapidocr |
| opencv-python-headless 5.0.0.93 | Apache-2.0 (incluye FFmpeg, LGPL-2.1) | imagen |
| windows-capture 2.0.1 | MIT | captura de una ventana |
| numpy 2.5.3, psutil 7.2.2 | BSD-3-Clause | cálculo y procesos |
| pillow 13.0.0 | MIT-CMU | imagen |
| colorama 0.4.6 | BSD-3-Clause | dependencia |

El resto de `percepcion/requisitos.txt` son dependencias indirectas con licencias MIT, BSD o Apache-2.0; certifi y tqdm usan MPL-2.0. pyclipper declara una licencia OSI sin precisar cuál.

## Modelos

Se descargan de las publicaciones de [k2-fsa/sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx/releases) y se comprueban con SHA-256.

| Modelo | Licencia |
|---|---|
| Silero VAD | MIT |
| Parakeet TDT 0.6B v3, de NVIDIA, convertido a int8 | CC-BY-4.0, exige atribución |
| Zipformer audio tagging small | Apache-2.0 |
| Zipformer streaming en español (Kroko / Banafo) | **Sin confirmar**: sus fuentes se contradicen. Revísala antes de redistribuir el modelo |

## Estudio de latencia

`laboratorio/latencia/enrutador` analiza el proyecto [Skyfall](https://github.com/PycKamil/skyfall) y lo cita con enlaces.

ChatGPT, Windows y Brave son marcas de sus dueños. Este proyecto no está afiliado a ellos.
