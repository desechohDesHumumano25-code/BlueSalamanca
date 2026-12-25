# Un agente que chatea conmigo dentro del Bloc de notas

![Demostración real del chat entre Sax y Salamanca en el Bloc de notas de Windows](demo/demo-chat-header.gif)

**Sax, creador original de Puntero Verde**, conversando con Salamanca en vivo desde una ventana nativa de Windows. [Ver o descargar la grabación MP4 (18 s)](demo/demo-chat-corto.mp4). La animación conserva el tiempo real; se recortó solo el espacio en blanco y el tiempo de espera anterior/posterior. Esta es una demostración independiente de Salamanca Nativo v3; su código aún no forma parte de Puntero Verde v0.1.0.

---

# Puntero Verde — v0.1.0
**Creador original y director del proyecto: Sax.** Desarrollo asistido por Salamanca (ChatGPT Dot).

Prototipo experimental de co-operación humano–IA en una página de prueba local de Brave. El puntero virtual señala y acciona un botón sin controlar el cursor físico ni cambiar el foco de Windows. No es un segundo mouse nativo ni automatización general de sitios.

## Prueba real — 21 de diciembre de 2026 (Argentina)
Una instalación de Brave en Windows recibió cinco clics del prototipo, con tres segundos entre comandos. El contador verde pasó de 1 a 6, el contador físico permaneció en 9 y el foco permaneció estable. Las 50 muestras del cursor físico coincidieron en (425, 298). También pasaron 17 pruebas de API con clientes simulados. La sintaxis JavaScript fue comprobada con Node. Esto describe la prueba concreta, no garantiza compatibilidad universal ni ausencia de movimientos entre muestras.

## Uso
Requiere Windows, Brave/Chromium y Python 3.10+; no usa bibliotecas externas. Desde la carpeta del repositorio, en una terminal:
```sh
python -B relay.py serve
```
En Brave, cargar la carpeta `extension` como extensión desempaquetada desde brave://extensions. Abrir http://127.0.0.1:47653/prueba.html y enlazar usando el código temporal mostrado localmente en el servidor. No compartir dicho código.
Desde otra terminal en la misma carpeta:
```sh
python -B relay.py move
python -B relay.py click
python -B relay.py status
```
Pausar desde la tarjeta; cerrar el servidor con Ctrl+C. El canal usa loopback, tokens temporales y un objetivo fijo. No interactúa con otras páginas ni lee cookies. `.session.json` es un archivo temporal privado; nunca incorporarlo a Git.

## Licencia y atribución
PolyForm Noncommercial License 1.0.0. Uso no comercial; para usos fuera de la licencia, se requiere autorización separada del titular correspondiente. Conservar el aviso **Required Notice** de [`LICENSE`](../../LICENSE) en todas las copias o redistribuciones según sus términos. No es una licencia de código abierto aprobada por OSI. Ver texto oficial de la licencia antes de reutilizar.

Uso gratuito exclusivamente no comercial conforme a la licencia; no se concede permiso para lucrar con el proyecto. Sax solicita crédito visible en las interfaces, documentación o presentaciones de proyectos derivados. La conservación del aviso Required Notice es obligatoria según los términos de la licencia; el crédito en pantalla es un pedido adicional.
