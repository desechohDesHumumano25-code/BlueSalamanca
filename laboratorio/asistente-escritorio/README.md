# BlueSalamanca

[English](README.en.md) · [Historial](CHANGELOG.md) · [Auditoría de latencia](BRIDGE-AUDIT.md) · [Licencia](../../LICENSE)

**Estado: INCONCLUSO respecto del objetivo original.** La meta era pedirle algo a un Dot por chat o voz y que viera y usara cualquier programa de Windows mientras la persona seguía trabajando. Eso no se logró. Sí funcionó un recorrido más acotado: una aplicación local envía una imagen de prueba y un pedido; el Dot devuelve una respuesta o propuesta; la persona decide si la aplicación puede ejecutar esa acción.

## Qué se puede probar

| Destino | Qué comparte la aplicación y qué puede hacer |
|---|---|
| **Bloc de notas** | Abre un Bloc de prueba nuevo, no un documento existente. Puede enviar una foto puntual para una pregunta. Con confirmación separada, puede escribir una línea de prueba en un editor vacío o solicitar el cierre de un Bloc vacío, sin descartar cambios. |
| **Calculadora** | La persona abre la Calculadora de Windows en modo Estándar. La consulta comparte **sólo el visor**. La única propuesta de acción admitida es pasar de 0 a 7: se pide una propuesta y se confirma en el panel principal. Si no se puede verificar el destino, no se pulsa nada. |
| **Lienzo propio** | La persona dibuja primero. Puede enviar la imagen del lienzo y pedir un trazo. La propuesta aparece como vista previa; confirmar permite pintar una sola línea. Recuperar el turno detiene el trazo; los píxeles ya pintados no se deshacen. No es control de Paint. |

La pregunta visual no autoriza una acción. Las propuestas tienen vencimiento y se comprueba el destino de nuevo. No hay video continuo, micrófono, captura general del escritorio ni segundo mouse del sistema. La voz opcional usa síntesis local de Windows para **leer** respuestas; no escucha órdenes.

## Compilar y probar

Distribución de **código fuente** para Windows x64; no incluye binarios, el Bridge, servicios ni credenciales. Se necesita MSVC con herramientas de C++ y Windows SDK compatibles con Windows Graphics Capture y UI Automation.

Si recibiste un ZIP con un SHA-256 de referencia por un canal confiable, verificá el ZIP **antes** de extraer y compilar. Si usás Git, comprobá que estás en la revisión que querías evaluar; no tomes una rama cambiante como identificación de la versión.

1. Abrí **x64 Native Tools Command Prompt for Visual Studio**, situate en la raíz de esta copia y ejecutá `Compilar.cmd`.
2. Antes de ejecutar, podés calcular el SHA-256 del EXE que compilaste con `Get-FileHash -Algorithm SHA256 -LiteralPath .\BlueSalamanca.exe` en PowerShell, en la raíz del proyecto. Comparar contra una referencia confiable detecta cambios; un hash solo no acredita el origen y dos compilaciones no tienen por qué ser idénticas.
3. En el mismo CMD, ejecutá `start "" /wait .\BlueSalamanca.exe --selftest` y después `echo %ERRORLEVEL%`. El resultado esperado es 0. Las pruebas no requieren los cuatro programas de integración, ni una sesión real del Dot. No abren la interfaz, no inyectan entrada y no prueban contra el proveedor real.
4. **Sólo para la prueba interactiva:** después de compilar, ejecutá `.\Inicializar-Lab.ps1` desde PowerShell, en la raíz del proyecto. El script copia el ejecutable a un único espacio local en `%LOCALAPPDATA%\BlueSalamancaLab`; si el destino ya existe o no es verificable, se detiene. No borres una carpeta o un recibo para eludir un bloqueo. Cerrá otras versiones de laboratorio antes de la prueba: este paquete no puede excluir versiones privadas que usen otra carpeta.

Para una consulta real se necesita un Bridge compatible, ya instalado, conectado y autorizado por su dueño. Configurá **sólo para ese proceso o sesión** las siguientes variables con rutas locales absolutas a los archivos correctos. Son rutas, no claves:

| Variable | Archivo que identifica |
|---|---|
| `BLUESALAMANCA_PYTHON` | Intérprete de Python |
| `BLUESALAMANCA_BRIDGE_SCRIPT` | Script de la CLI del Bridge |
| `BLUESALAMANCA_CODEX_EXE` | Ejecutable de la CLI de Codex |
| `BLUESALAMANCA_GIT_EXE` | Ejecutable de Git |

Para iniciar el laboratorio, ejecutá `& "$env:LOCALAPPDATA\BlueSalamancaLab\BlueSalamanca.exe"` en la misma sesión de PowerShell en la que fijaste las rutas.

**Primera prueba sugerida:** abrí la Calculadora en Estándar y dejala en 0. Seleccionala en el panel, poné dos cifras inventadas, abrí la charla y preguntá qué número se ve. Autorizá sólo ese recorte. La respuesta debería coincidir sin cambiar el visor. No hace falta probar la acción del 7 para verificar lectura.

## Qué se verificó, y qué no

En los prototipos de Windows se observaron lectura de imágenes sucesivas por el Bridge, una respuesta visual de texto, escritura y cierre confirmados de un Bloc de prueba y un trazo que cambió píxeles reales del lienzo. No se demostró control universal. En pruebas de esa instalación, algunos pedidos tardaron aproximadamente **19–107 s**; no es un plazo garantizado ni una medición del tiempo del modelo.

La compilación original V0.13.4 pasó **438/438** comprobaciones automáticas, con Bridge y proveedores simulados; algunas pruebas usan píxeles, archivos, tuberías e hilos locales reales. No son 438 ensayos de escritorio de extremo a extremo.

**Verificación de esta distribución:** Compilación con MSVC x64: código de salida 0. El ejecutable compilado pasó 441/441 pruebas con `--selftest` (213 de núcleo, 77 de lienzo, 128 de integración, 5 de tuberías y 18 de efectos), código de salida 0. No se usaron GUI, UI Automation, captura, audio, red ni un Bridge real.

Usá **sólo datos inventados**. Cuando autorizás una foto, se envía al Bridge y también puede quedar conservada como evidencia local. No subas capturas, trazas, estado del laboratorio ni configuración. Si una acción pudo haberse emitido y el proveedor no responde, el panel conserva el bloqueo: no puede retirarla ni garantizar su resultado. No repitas la orden incierta.
