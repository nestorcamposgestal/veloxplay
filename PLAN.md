# VeloxPlay: plan de baja latencia, reescalado e interfaz de consola

VeloxPlay es el proyecto personal de Néstor basado en chiaki-ng (cliente abierto de PS Remote Play). Repo privado: `nestorcamposgestal/veloxplay`. Objetivo: la menor latencia posible jugando a la PS5 desde Windows (Mac después), buena imagen y una interfaz de consola manejable con mando.

Análisis completo: documento «Análisis de chiaki-ng: latencia, reescalado e interfaz» en Claude Docs. Base analizada: upstream `chiaki-ng/chiaki-ng`, commit `43728af` (3 nov 2026).

## Cómo se trabaja

- `main` sigue igual que upstream (`chiaki-ng/chiaki-ng`, remoto `upstream`); todo el trabajo va en ramas propias. Para actualizar: `git fetch upstream main` y avanzar `main`.
- Desarrollo en la nube; GitHub compila el `.exe` con `.github/workflows/build-windows-x86.yml`.
- Néstor prueba el `.exe` en su PC personal con su PS5 y devuelve logs. Cada vuelta = cambio → compilación en GitHub → prueba → corrección.
- Cambios pequeños y fáciles de proponer upstream como pull request.

## Lo que ya existe (no rehacer)

| Parte | Dónde |
| --- | --- |
| Flush del fotograma en cuanto hay datos suficientes (FEC) | `lib/src/videoreceiver.c:215` |
| Elección automática de decodificador por hardware | `gui/src/qmlbackend.cpp:1038` |
| Vsync desactivado por defecto, swapchain de 1 imagen | `gui/include/settings.h:263`, `gui/src/qmlmainwindow.cpp:6023` |
| Direct frame mapping activado por defecto | `gui/include/settings.h:521` |
| FSR 1 y FSRCNNX como hooks de mpv | `gui/src/qmlmainwindow.cpp:5328`, `gui/res/shaders/` |
| Logs `[latency]` por etapa | `gui/src/qmlmainwindow.cpp` |

## Perfiles (Equilibrado por defecto)

| | Competitivo | Equilibrado (por defecto) | Calidad |
| --- | --- | --- | --- |
| Reescalado | FSR o ninguno | FSR, o MWSR en gráficas integradas | FSRCNNX |
| Nitidez y filtros | Mínimos | Nitidez suave | Todos, deband incluido |
| Sincronización | Sin vsync (tearing posible) | MAILBOX (o FIFO_LATEST_READY) | FIFO |
| HDR | No | Si la pantalla lo admite | Sí |

Activos en los tres perfiles (no cuestan calidad): prioridad alta de hilos de red y vídeo, modo streaming del Wi‑Fi en Windows, interfaz quieta durante la partida.

## Fases

Cada fase se cierra solo si la medición mejora o no empeora.

### 1. Base y medición en Windows
- [x] Repo `veloxplay` con `main` = upstream (commit `43728af`) y rama de trabajo `nestor/plan`.
- [x] Comprobar que `build-windows-x86.yml` (solo se lanza a mano, `workflow_dispatch`) genera el `.exe` en VeloxPlay y anotar cuánto tarda: el repo es privado y los minutos de Windows en GitHub Actions son limitados. Tarda unos 30 min (17 de ellos compilando las dependencias de vcpkg, que no tienen caché) y genera el instalador y el zip portable. Ahora también se lanza con cada push a `feat/**` (un commit con `[skip ci]` no lo lanza). Necesitó varios arreglos porque estaba roto también en upstream (detalle en el PR de las fases 1 y 2).
- [x] Opción para activar logs `[latency]` y estadísticas en pantalla sin recompilar. Ya existía: *Verbose Logging* (Ajustes → Config) saca los `[latency]` de esperas y picos; el detalle por etapa cada segundo necesita además la variable de entorno `CHIAKI_VERBOSE_LOG_NOISE=1`; las estadísticas en pantalla son *Show Stream Stats During Gameplay* (Ajustes → Audio/Wifi). Nuevo: línea `[latency-summary]` cada 10 s, siempre activa (media y p95 de decode, queue, render, present y total, más fotogramas perdidos y sustituidos), sin bloquear el vídeo.
- [ ] Medir la línea base: grabación a 240 fps (pulsación → cambio en pantalla), ≥ 20 pulsaciones, media y percentil 95.

### 2. Perfiles y ajustes gratuitos
- [x] Perfiles Competitivo / Equilibrado / Calidad sobre los presets de libplacebo (`gui/src/settings.cpp:689`, `gui/src/qmlmainwindow.cpp:6676`). Ajuste *Stream Profile* en Ajustes → Video y en el menú de partida, más *Custom* (Personalizado) con los ajustes de antes. Pendiente: MWSR en integradas (fase 4) y FIFO_LATEST_READY.
- [x] MAILBOX con vsync activado en vez de FIFO (`gui/src/qmlmainwindow.cpp:6026`; el comentario ya lo pide). Si la superficie no lo ofrece, FIFO; el modo elegido sale en `[present] swapchain_create`.
- [x] Prioridad de hilos registrando `chiaki_thread_set_affinity_cb` (`lib/src/thread.c:143`, hoy nadie lo registra): MMCSS "Games" en Windows, QoS user-interactive en macOS. Takion, feedback, frame (decodificación), render y present; se revierte al acabar cada hilo (`[thread-priority]` en el log).
- [x] Modo streaming del Wi‑Fi en Windows durante la sesión (`SetSocketMediaStreamingMode` o `WlanSetInterface` con `wlan_intf_opcode_background_scan_enabled`). `WlanSetInterface` (background scan off + media streaming on) en la interfaz Wi‑Fi de la ruta a la consola; se restaura al acabar y, si la app se cerró mal, al arrancar la siguiente vez. Ajuste *Wi-Fi Streaming Mode During Stream* (Audio/Wifi), activado por defecto; `[wifi]` en el log.
- [x] `AV_CODEC_FLAG_LOW_DELAY` y hilos por slice en software (`lib/src/ffmpegdecoder.c:109`).

### 3. Backend D3D11 en Windows
- [ ] Un solo `ID3D11Device` para D3D11VA, libplacebo (`pl_d3d11_create`) y Qt Quick (`QQuickGraphicsDevice::fromDeviceAndContext`).
- [ ] Fotogramas sin copia: envolver las texturas de D3D11VA con `pl_d3d11_wrap` (el mapeo automático de libplacebo sigue en borrador: MR 273 y 533).
- [ ] Swapchain flip-model (`FLIP_DISCARD`), `ALLOW_TEARING`, latencia máxima 1 y objeto waitable.
- [ ] Vulkan se mantiene como alternativa y referencia.
- Criterio: menos latencia que Vulkan en la misma máquina, sin perder el reescalado.

### 4. Reescalado ligero
- [ ] MWSR (MIT, ya tiene hook mpv/libplacebo) y SGSR 1 (BSD-3) como hooks junto a FSR.
- [ ] Elección automática según gráfica y tamaño de ventana; sin reescalado a 1080p o menos.
- [ ] Control de nitidez en el menú de partida.
- Criterio: < 2 ms por fotograma en la gráfica de Néstor a la resolución de su pantalla.

### 5. Interfaz de consola
- [ ] Inicio con tarjetas de consola (estado, despertar), pantalla de conexión, menú en partida (latencia, bitrate, pérdida, perfil, nitidez) y ajustes.
- [ ] Todo navegable con mando; animaciones con tipos Animator; nada animado durante la partida.
- [ ] Diseño propio: sin logos, nombres, iconos, sonidos ni tipografía de Sony.
- Criterio: la latencia no cambia con la interfaz nueva.

### 6. Mac con Metal y MetalFX (después)
- [ ] Renderizador Metal propio (libplacebo no tiene backend Metal), MetalFX espacial y VideoToolbox.

## Reglas

- Licencia AGPL-3.0: el fork es abierto; si se distribuye, se publica el código.
- No usar ni descompilar PX Play (su EULA lo prohíbe); solo sus notas públicas como referencia.
- No añadir marcas ni recursos de Sony.
- Nada de generación de fotogramas: añade al menos un fotograma de retraso.
