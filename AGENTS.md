# AGENTS.md — Reglas permanentes de 3MediaDS

Este documento define las reglas obligatorias para cualquier sesión de desarrollo o contribución sobre **3MediaDS**.

## Hardware objetivo
- **New Nintendo 3DS / New Nintendo 2DS XL** (CPU a 804 MHz, caché L2 y memoria extendida).
- Siempre habilitar el modo de aceleración al inicio de la aplicación mediante `osSetSpeedupEnable(true)`.
- Respetar las resoluciones nativas de doble pantalla: superior `400x240`, inferior táctil `320x240`.

## Servicios de `libctru` y `meta/app.rsf`
- Cada vez que se agregue (o elimine) un servicio nuevo de `libctru` (por ejemplo `ndm:u`, `http:C`, `ssl:C`, `am:u`, etc.), se debe actualizar `meta/app.rsf` (`ServiceAccessControl`) **en el mismo cambio** para mantener la compatibilidad con empaquetado `.cia`.
- No solicitar permisos que la aplicación no utilice.

## Memoria
- Usar **`linearAlloc` / `linearFree`** para búferes de **audio (`NDSP`), cámara (`CAMU`) y video (`MVD`)** que requieran memoria lineal/contigua accesible por DSP, GPU o hardware multimedia.
- **Nunca** confundir ni intercambiar memoria lineal (`linearAlloc`/`linearFree`) con heap estándar (`malloc`/`calloc`/`free`).
- Verificar siempre el valor de retorno de cada asignación y liberar todos los recursos en la ruta de salida o error.

## Privacidad y código abierto (MIT)
- **Prohibido hardcodear** URLs, direcciones IP, nombres de usuario, contraseñas o tokens de Navidrome (u otros servicios) en el código fuente, headers o scripts.
- Toda configuración personal debe leerse en tiempo de ejecución desde `sdmc:/3ds/3MediaDS/config.json` (usar `config.example.json` como plantilla segura).
- **Prohibido subir al repositorio** binarios compilados (`.3dsx`, `.cia`, `.elf`, etc.), archivos propietarios o volcados de consola (`dspfirm.cdc`, `boot9.bin`, `aeskeydb.bin`, `seeddb.bin`, `.tik`, `.cert`) ni multimedia con copyright.
- Respetar las licencias originales de cualquier librería agregada en `third_party/` o fuente/recurso en `romfs/`.

## Flujo de trabajo modular
- Modificar **un solo módulo por iteración** (`source/ui/`, `source/audio/`, `source/net/`, `source/input/`, `source/media/`).
- Verificar la compilación limpia con `make` (sin errores ni nuevos warnings evitables) antes de cerrar cada cambio.
- Mantener la separación de responsabilidades entre interfaz, audio, red, entrada y multimedia.

## Estructura del repositorio
- `source/ui/` — Interfaz de doble pantalla con `citro2d` / `citro3d`.
- `source/audio/` — Reproducción local y decodificación (futuras fases).
- `source/net/` — Cliente Navidrome / Subsonic API sobre `libcurl` + `mbedtls`.
- `source/input/` — Lectura de botones, pantalla táctil, modo bolsillo y remapeo de `L`/`R`/`ZL`/`ZR`.
- `source/media/` — Visor de imágenes, cámara (`CAMU`) y video H.264 (`MVD`).
- `include/` — Cabeceras públicas del proyecto.
- `gfx/` — Sprites PNG propios y hojas `.t3s` para `tex3ds`.
- `romfs/` — Fuentes libres (OFL) y recursos de temas.
- `meta/` — Metadatos para `.cia` (`app.rsf`, `icon.png`, `banner.png`).
- `third_party/` — Librerías *header-only* con su archivo de licencia original.
