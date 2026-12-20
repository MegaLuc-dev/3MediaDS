# 3MediaDS
### Este proyecto ha sido creado con la asistencia de IA.
Reproductor multimedia dedicado de código abierto (licencia MIT) para **New Nintendo 3DS**, escrito en C/C++ con **devkitPro** (`devkitARM`, `libctru`, `citro2d`, `citro3d`).

El objetivo del proyecto es combinar una estética inspirada en reproductores MP3/MP4 de los años 2000 en doble pantalla (`400x240` superior, `320x240` táctil inferior) con:

- Reproducción de audio **FLAC** local y en streaming vía **Navidrome (Subsonic API)**.
- Visor de fotos.
- Cámara integrada (`CAMU`).
- Reproducción de video H.264 por hardware (`MVD`).
- Modo bolsillo con tapa cerrada (`aptSetSleepAllowed` + `GSPLCD`).
- Remapeo de `L`, `R`, `ZL` y `ZR` con pulsación corta y larga.

> **Estado actual:** Fase Alpha - Música local y compatibilidad con servidores Subsonic.

## Requisitos

Instala [devkitPro](https://devkitpro.org/) y los paquetes necesarios para 3DS:

```bash
dkp-pacman -S 3ds-dev 3ds-curl 3ds-mbedtls
```

Asegúrate de tener definidas las variables de entorno `DEVKITPRO` y `DEVKITARM` (normalmente cargadas desde `/etc/profile.d/devkit-env.sh`).

## Configuración

Los datos personales de Navidrome y tus preferencias de controles **nunca** se guardan en el repositorio.

1. Copia la plantilla de configuración:

   ```bash
   cp config.example.json config.json
   ```

2. Edita `config.json` con tu servidor, credenciales y mapeo de botones (`L`, `R`, `ZL`, `ZR`).
3. Copia el archivo a la tarjeta SD de tu consola en:

   ```text
   sdmc:/3ds/3MediaDS/config.json
   ```

`config.json` está excluido explícitamente en `.gitignore`.

## Compilación

Desde la raíz del proyecto:

```bash
make
```

Esto generará `3MediaDS.3dsx` (y `3MediaDS.smdh` / `3MediaDS.elf` en el proceso).

Para limpiar los archivos generados:

```bash
make clean
```

## Estructura del proyecto

- `source/ui/` — Interfaz de doble pantalla (`citro2d` / `citro3d`).
- `source/audio/` — Motor de audio local y decodificación.
- `source/net/` — Cliente Navidrome / Subsonic API.
- `source/input/` — Entrada, remapeo de botones y modo bolsillo.
- `source/media/` — Visor de imágenes, cámara (`CAMU`) y video (`MVD`).
- `include/` — Cabeceras del proyecto.
- `gfx/` — Sprites PNG propios y archivos `.t3s` de `tex3ds`.
- `romfs/` — Fuentes libres OFL y recursos de temas.
- `meta/` — Archivos para empaquetado `.cia` (`app.rsf`, `icon.png`, `banner.png`).
- `third_party/` — Librerías *header-only* con sus licencias originales.

## Reglas de desarrollo

Consulta [AGENTS.md](AGENTS.md) para ver las convenciones permanentes de hardware, servicios de `libctru`, manejo de memoria lineal y privacidad.

## Licencia

Distribuido bajo la licencia [MIT](LICENSE).
