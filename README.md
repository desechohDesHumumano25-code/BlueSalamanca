# BlueSalamanca

**Español** · [English](README.en.md)

Tu Dot de ChatGPT ve y oye la ventana que tú elijas. Hablas con él en un chat pequeño que queda siempre encima, y te contesta en una burbuja sin que cambies de programa. Todo en una sola ventana para Windows.

Creado por **Sax**. Gratis para uso no comercial.

![Panel de BlueSalamanca](docs/panel.png)

## Qué hace

| Parte | Para qué |
|---|---|
| **Chat** | Pone la app de ChatGPT en pequeño (480 × 600) y siempre encima. Ahí lees, escribes y llamas |
| **Compartir ventana** | Eliges una ventana. Tu Dot recibe su imagen y lo que suena en ella, con las voces pasadas a texto |
| **Burbuja** | Muestra la respuesta encima de lo que estés haciendo. Cambias letra, color y transparencia |
| **Láminas de vídeo** | Convierte un clip en láminas numeradas, con hora y texto, para mandárselas a tu Dot |
| **Traspasar** | Ves el chat o la burbuja, pero los clics pasan a lo que haya detrás |

## Qué necesitas

- Windows 10 u 11 de 64 bits
- [Python](https://www.python.org/downloads/) 3.12, 3.13 o 3.14
- .NET 10 Runtime, para el sonido: `winget install Microsoft.DotNet.Runtime.10`
- La app de ChatGPT para Windows, con un Dot que pueda leer archivos de tu PC
- 1,4 GB libres. Se descargan unos 820 MB una sola vez

## Instalar

1. Descarga el proyecto (**Code → Download ZIP**) y descomprímelo.
2. Abre `Instalar.cmd`. No pide administrador ni instala servicios.
3. Abre `BlueSalamanca.cmd`.

La primera vez, pulsa **copiar instrucciones**, pégalas en el chat de tu Dot y envíalas. Le dicen dónde leer lo que compartes. Si mueves la carpeta, repite este paso.

## Usarlo

1. Pulsa **Compartir ventana** y elige una.
2. Pregunta en el chat: «¿qué acaba de pasar?».
3. Para cortar, pulsa **Detener**. **No oír** corta solo el sonido.

La luz indica el estado: gris, nada; verde, compartiendo; ámbar, conectando o en pausa; rojo, fallo.

El botón **—** guarda la ventana en un icono junto al reloj, a veces dentro de la flechita. Un clic la devuelve y el botón derecho abre el menú. Lo que compartes sigue en marcha.

En **Ajustes** cambias el nombre de tu Dot, el tamaño, la transparencia y la burbuja. Arriba están el modo día o noche y el idioma, español o inglés. La primera vez usa el idioma de Windows y el modo noche; después recuerda lo que elijas. Si cambias de idioma, copia otra vez las instrucciones para que tu Dot conteste en ese idioma.

## Privacidad

- Solo captura la ventana que eliges. Nunca escucha a ChatGPT.
- La imagen y la voz se procesan en tu PC. Llegan a ChatGPT cuando tu Dot lee los archivos para contestarte.
- Al detener o cerrar se borra lo que se vio y oyó. Las láminas se quedan hasta que tú las borres.
- No lee tu chat, no escribe en él y no usa claves ni APIs de pago.
- Al cambiar de pestaña del navegador se pone en pausa, para no enseñar otra cosa. Se puede apagar en Ajustes.

## Límites

- El chat no baja de 480 × 600: lo impone la app de ChatGPT.
- No se ve sobre juegos en pantalla completa exclusiva.
- Si minimizas la ventana compartida, se detiene.
- La voz está preparada para español. En otros idiomas puede fallar más.
- Los programas no están firmados, así que Windows puede avisarte al abrirlos.

## Carpetas

| Carpeta | Contenido |
|---|---|
| `programa` | La ventana, el chat, la burbuja y las láminas |
| `percepcion` | El oído y la lectura de pantalla |
| `vision` | La captura de una ventana |
| `pruebas` | Comprobaciones automáticas |
| [`laboratorio`](laboratorio/README.md) | De dónde salió: Puntero Verde, el primer prototipo en C++ y los estudios de velocidad |

<details>
<summary>Para quien programa</summary>

```powershell
percepcion\entorno\Scripts\python.exe -B pruebas\prueba_aspecto.py C:\carpeta\temporal
percepcion\entorno\Scripts\python.exe -B pruebas\prueba_junto.py C:\carpeta\temporal C:\ruta\video_con_voz.webm
percepcion\entorno\Scripts\python.exe -B pruebas\prueba_brusco.py C:\carpeta\temporal
```

`prueba_junto` necesita Microsoft Edge, un vídeo de más de un minuto y la app de ChatGPT abierta. `prueba_brusco` también usa la app.

El puente de sonido se compila con `dotnet build percepcion\puente_audio\PuenteAudio.csproj -c Release`.

</details>

## Licencia

[PolyForm Noncommercial 1.0.0](LICENSE). Puedes usarlo, cambiarlo y compartirlo gratis, con dos condiciones:

- **Nombra a Sax**: conserva la línea `Required Notice` de la licencia en cada copia o versión.
- **Sin uso comercial.** Para eso hace falta permiso aparte.

Las piezas de otras personas están en [AVISOS.md](AVISOS.md). Este proyecto no es oficial ni está afiliado a OpenAI.
