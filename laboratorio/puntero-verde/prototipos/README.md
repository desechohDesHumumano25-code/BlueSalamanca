# Prototipos de Puntero Verde

Última versión de cada ensayo del 22 de diciembre de 2026. Son piezas de laboratorio: no controlan aplicaciones ajenas ni forman parte del programa principal.

| Carpeta | Qué prueba | Comprobado | Sin comprobar |
|---|---|---|---|
| `puntero-nativo` | Un puntero propio que actúa sobre ventanas de ensayo sin tocar tu ratón ni el foco | 73 de 73 pruebas automáticas | Uso real en pantalla de esta versión |
| `voz-segura` | Que el micrófono quede cerrado de verdad al soltar | 46 de 46 pruebas simuladas | Micrófono real |
| `navegador` | Un navegador con permiso por página, que se retira al cambiar de documento | 60 de 60 pruebas de reglas | Sitios externos |
| `coordinador` | Reparto de tareas entre agentes sin repetir envíos dudosos | 24 de 24 pruebas simuladas | Servicios reales |

## Probar

```powershell
python -B voz-segura\pruebas.py
python -B coordinador\tests.py
```

`puntero-nativo` y `navegador` se compilan con su `Compilar.cmd`. El navegador necesita WebView2 y una carpeta fija, `D:\SalamancaLabs\SalamancaBrowserV3`.
