# DOOM (código original id Software, linuxdoom-1.10) → Android

Port del código fuente original de Doom (GPL) a Android. No es una copia/clon:
es el mismo motor, con una capa nueva de plataforma.

## Qué hay
- `app/src/main/cpp/engine/`   código original de Doom, con arreglos para 64 bits.
- `app/src/main/cpp/platform/` capa de Android: vídeo (ANativeWindow), sonido
  (AAudio, mezclador original), entrada táctil, hilo del motor, logs a logcat.
- `app/src/main/java/`         app: importar WAD, superficie 4:3, controles táctiles.

## Compilar
1. Instala Android Studio + SDK + NDK + CMake (desde SDK Manager).
2. Abre la carpeta `DoomAndroid` con Android Studio. Él genera el Gradle wrapper.
3. Conecta un móvil (depuración USB) y pulsa Run.

## Datos del juego (WAD)
El código es libre; los niveles y gráficos originales no. En la primera ejecución
la app pide un WAD: `doom1.wad` (shareware), tu `doom.wad`/`doom2.wad`, o
`freedoom1.wad`/`freedoom2.wad` (libres). Debe llamarse así (en minúsculas).

## Controles
Palanca izquierda: avanzar/retroceder y girar. Arrastrar en la derecha: girar.
FIRE, USE, RUN (interruptor), MAP, 1-7 armas. MENU/OK/Y para menús (también el botón Atrás).

## Estado (sé honesto contigo mismo)
- NO está probado en un móvil ni compilado con el NDK: este entorno no tenía NDK.
- Sí probado: el motor compila y arranca en 64 bits en PC (con ASan) hasta pedir el WAD.
- Sin música (hay stubs). Sin multijugador en red.
- Los ajustes de sensibilidad (`LOOK_SCALE` en ControlsView.java) habrá que afinarlos.

## Licencia
Código de Doom: GPL v2 (ver LICENSE.TXT). Si publicas tu versión, publica el código.
