# VeloxPlay: plan de baja latencia, reescalado e interfaz de consola

VeloxPlay es el proyecto personal de Néstor basado en chiaki-ng (cliente abierto de PS Remote Play). Repo privado: `nestorcamposgestal/veloxplay`. Objetivo: la menor latencia posible jugando a la PS5 desde Windows (Mac después), buena imagen y una interfaz de consola manejable con mando.

Análisis completo: documento «Análisis de chiaki-ng: latencia, reescalado e interfaz» en Claude Docs. Base analizada: upstream `chiaki-ng/chiaki-ng`, commit `43728af` (3 nov 2026).

## Cómo se trabaja

- `main` es VeloxPlay desde finales de diciembre de 2026 (decisión de Néstor); antes era una copia de upstream. El trabajo va en ramas propias y entra en `main` con pull requests. Para traer lo nuevo de upstream (`chiaki-ng/chiaki-ng`, remoto `upstream`): `git fetch upstream main` y, en una rama, `git merge upstream/main`.
- Desarrollo en la nube; GitHub compila el `.exe` con `.github/workflows/build-windows-x86.yml`.
- Néstor prueba el `.exe` en su PC personal con su PS5 y devuelve logs. Cada vuelta = cambio → compilación en GitHub → prueba → corrección.
- Los cambios se pueden comprobar antes en la nube, con Wine y un vídeo en lugar de la consola: `scripts/dev/README.md`. No vale para medir latencia.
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
| Reescalado | FSR o ninguno | FSR, o MWSR en gráficas integradas | VeloxSR (propio) |
| Nitidez y filtros | Mínimos | Nitidez suave | Todos, deband incluido |
| Sincronización | Sin vsync (tearing posible) | MAILBOX (o FIFO_LATEST_READY) | FIFO |
| HDR (en «Automático») | No | Si la pantalla lo tiene encendido | Si la pantalla lo tiene encendido |

Activos en los tres perfiles (no cuestan calidad): prioridad alta de hilos de red y vídeo, modo streaming del Wi‑Fi en Windows, interfaz quieta durante la partida.

## Fases

Cada fase se cierra solo si la medición mejora o no empeora.

### 1. Base y medición en Windows
- [x] Repo `veloxplay` con `main` = upstream (commit `43728af`) y rama de trabajo `nestor/plan`.
- [x] Comprobar que `build-windows-x86.yml` (solo se lanza a mano, `workflow_dispatch`) genera el `.exe` en VeloxPlay y anotar cuánto tarda: el repo es privado y los minutos de Windows en GitHub Actions son limitados. Tarda unos 30 min (17 de ellos compilando las dependencias de vcpkg, que no tienen caché) y genera el instalador y el zip portable. Ahora también se lanza con cada push a `feat/**` (un commit con `[skip ci]` no lo lanza). Necesitó varios arreglos porque estaba roto también en upstream (detalle en el PR de las fases 1 y 2).
- [x] Opción para activar logs `[latency]` y estadísticas en pantalla sin recompilar. Ya existía: *Verbose Logging* (Ajustes → Config) saca los `[latency]` de esperas y picos; el detalle por etapa cada segundo necesita además la variable de entorno `CHIAKI_VERBOSE_LOG_NOISE=1`; las estadísticas en pantalla son *Show Stream Stats During Gameplay* (Ajustes → Audio/Wifi). Nuevo: línea `[latency-summary]` cada 10 s, siempre activa (media y p95 de decode, queue, render, present y total, más fotogramas perdidos y sustituidos), sin bloquear el vídeo.
- [ ] Medir la línea base con `[latency-summary]` (media y p95 de `total`), en la misma máquina, juego y red para todas las comparaciones. Sustituye a la grabación a 240 fps, descartada por Néstor: no incluye la red, la consola ni la pantalla, pero sí todo lo que cambia VeloxPlay.

### 2. Perfiles y ajustes gratuitos
- [x] Perfiles Competitivo / Equilibrado / Calidad sobre los presets de libplacebo (`gui/src/settings.cpp:689`, `gui/src/qmlmainwindow.cpp:6676`). Ajuste *Stream Profile* en Ajustes → Video y en el menú de partida, más *Custom* (Personalizado) con los ajustes de antes.
- [x] MAILBOX con vsync activado en vez de FIFO (`gui/src/qmlmainwindow.cpp:6026`; el comentario ya lo pide). Si la superficie no lo ofrece, FIFO_LATEST_READY y, en último lugar, FIFO; el modo elegido sale en `[present] swapchain_create`.
- [x] Prioridad de hilos registrando `chiaki_thread_set_affinity_cb` (`lib/src/thread.c:143`, hoy nadie lo registra): MMCSS "Games" en Windows, QoS user-interactive en macOS. Takion, feedback, frame (decodificación), render y present; se revierte al acabar cada hilo (`[thread-priority]` en el log).
- [x] Modo streaming del Wi‑Fi en Windows durante la sesión (`SetSocketMediaStreamingMode` o `WlanSetInterface` con `wlan_intf_opcode_background_scan_enabled`). `WlanSetInterface` (background scan off + media streaming on) en la interfaz Wi‑Fi de la ruta a la consola; se restaura al acabar y, si la app se cerró mal, al arrancar la siguiente vez. Ajuste *Wi-Fi Streaming Mode During Stream* (Audio/Wifi), activado por defecto; `[wifi]` en el log.
- [x] `AV_CODEC_FLAG_LOW_DELAY` y hilos por slice en software (`lib/src/ffmpegdecoder.c:109`).

### 3. Backend D3D11 en Windows
Hecho en `gui/src/d3d11backend.cpp`. Se elige en Ajustes → Video → *Renderer Backend*; Vulkan sigue por defecto hasta que la medición diga cuál es más rápido. Si falla al arrancar o durante la partida, la app vuelve sola a Vulkan.

- [x] Un solo `ID3D11Device` para D3D11VA, libplacebo (`pl_d3d11_create`) y Qt Quick (`QQuickGraphicsDevice::fromDeviceAndContext`).
- [x] Fotogramas sin copia: envolver las texturas de D3D11VA con `pl_d3d11_wrap` (el mapeo automático de libplacebo sigue en borrador: MR 273 y 533).
- [x] Swapchain flip-model (`FLIP_DISCARD`), `ALLOW_TEARING`, latencia máxima 1 y objeto waitable.
- [x] Vulkan se mantiene como alternativa y referencia.
- [ ] Criterio, pendiente de medir por Néstor: menos latencia que Vulkan en la misma máquina, sin perder el reescalado. La decodificación D3D11VA y el HDR en pantalla tampoco se han podido probar sin gráfica.

### 4. Reescalado ligero
- [x] MWSR (MIT, ya tiene hook mpv/libplacebo) y SGSR 1 (BSD-3) como hooks junto a FSR (`gui/res/shaders/`). Además, RCAS de AMD (MIT) para la nitidez con cualquier reescalador.
- [x] Elección automática según gráfica y tamaño de ventana; sin reescalado a 1080p o menos. FSR en gráficas dedicadas y MWSR en integradas; sale en `[upscaler]`.
- [x] Control de nitidez en el menú de partida, y en Ajustes → Video.
- [ ] Criterio, pendiente de medir por Néstor: < 2 ms por fotograma en su gráfica a la resolución de su pantalla (`gpu_avg_ms` y `gpu_p95_ms` en `[latency-summary]`).

### 5. Interfaz de consola
- [x] Inicio con tarjetas de consola (estado, despertar), pantalla de conexión, menú en partida (latencia, bitrate, pérdida, perfil, nitidez) y ajustes.
- [x] Botones a los lados al mover el ratón durante la partida, con los bordes algo oscurecidos (`gui/src/qml/StreamButtons.qml`). Izquierda, consola: Home, Share, Options y touchpad, que se mantienen pulsados mientras se mantiene el clic. Derecha, app: pantalla completa, sonido (rueda para el volumen), micrófono, estadísticas, menú y desconectar. Se van solos a los 2,5 s o al hacer clic en la imagen, y sin mover el ratón no cuestan nada. Se quitan en Ajustes → Video.
- [x] Todo navegable con mando; animaciones con tipos Animator; nada animado durante la partida. La transición entre pantallas no puede ser un Animator: solo avanza al redibujar y dejaba la partida, menú incluido, transparente.
- [x] Diseño propio: sin logos, nombres, iconos, sonidos ni tipografía de Sony. Los ajustes heredados de chiaki-ng siguen diciendo PS4, PS5 y PSN donde hace falta para elegir el tipo de consola o la cuenta.
- [x] Conectar con un solo clic a una consola en reposo. Por internet: hasta 3 intentos (ninguno empieza pasados 90 s), 45 s de espera a que la consola se una, y nuestra dirección se vuelve a pedir por STUN si tiene más de 5 s, porque el router puede olvidarla mientras la consola despierta. En la red local, 60 s de espera. Un registro fallido ya no se da por parada del usuario.
- [x] Criterio: con la PS5 en reposo entra al primer clic. Confirmado por Néstor.
- [x] Ajuste de HDR: Automático, Encendido o Apagado, en el menú del stream y en Ajustes → Video. Quality pedía HDR siempre; con el HDR de Windows apagado, el blanco salía quemado. Ahora, si la pantalla lo tiene apagado, no se pide, y si la consola lo manda igual, se convierte.
- [ ] Criterio, pendiente de probar por Néstor: Quality y Balanced sin la imagen blanquecina. Aquí no se ha podido reproducir el fallo, porque Wine no ofrece HDR.
- [x] Display settings, Renderer settings y Color mapping con el diseño nuevo, como páginas del menú del stream y de Ajustes.
- [x] Botones laterales también en las pantallas de conexión: pantalla completa, sonido, menú y cancelar.
- [x] Métricas en una línea arriba a la derecha (fps, retraso de este PC y Mbps; pérdidas y fotogramas saltados solo cuando los hay), con su botón al mover el ratón. Se leen una vez por segundo y se dibujan junto con el siguiente fotograma, sin presentar uno de más.
- [ ] Criterio, pendiente de medir por Néstor: `[latency-summary]` igual con las métricas a la vista y sin ellas.
- [x] Sugerencia de bitrate, sin modo automático y con un interruptor apagado de serie en Ajustes → Stream (decisión de Néstor). Apagada no cuenta nada; encendida solo cuenta lo que ya llega y no envía nada por la red. La consola solo acepta el máximo al conectar, así que la app mide la partida y, de vuelta en el inicio, propone otro valor para la siguiente conexión; solo cambia si se acepta. Sube como mucho un 50 % por vez, hasta 50 Mbps a 1080p, tras 2 minutos sin apenas pérdidas usando ya el bitrate actual, y nunca si calcula que un fotograma tardaría más de 2 ms de más en llegar. Baja un 30 % si hay pérdidas en el 5 % de los segundos o más. No propone subir con el perfil Competitive ni con decodificación por software. Un «No», o un bitrate que dio pérdidas, se recuerda 14 días. Las reglas están en `lib/src/connectionstats.c`, con pruebas; cada partida deja una línea `[bitrate]` en el log.
- [ ] Criterio, pendiente de probar por Néstor: con la sugerencia encendida y tras una partida, la línea `[bitrate]` es coherente con lo que se vio. Interesa sobre todo `arrival_p95_ms` (lo que tarda en llegar un fotograma): aquí no hay consola con la que comprobar cuánto da, y de ello dependen las sugerencias de subir.
- [x] Quality ya no baja sola a una imagen más ligera (se probó y Néstor prefiere que no): el perfil elegido es siempre el que se ve. La regla de `gui/include/gpuload.h` solo sirve para el aviso y deja `[gpu] too_heavy` en el log.
- [x] Aviso en el menú de la partida cuando lo elegido es demasiado para la gráfica, con qué poner en su lugar.
- [x] En el menú de la partida, un clic en una opción solo la selecciona; con el ratón se cambia con sus flechas. Antes cualquier clic la cambiaba y se quedaba guardado, también para el chiaki-ng original si comparten el ajuste (como *Picture preset*).
- [x] Dibujar cuesta la mitad en Quality. La imagen se redondea a píxeles enteros: en casi todas las ventanas sobraba menos de un píxel y libplacebo volvía a filtrarla entera después del reescalador (con pantalla completa no pasaba). Y el color se amplía con `spline16` en vez del filtro polar. Con el vídeo de prueba en una ventana de 1517x853: Quality de 120 a 62 ms, Balanced a 2560x1430 de 249 a 149 ms. Son tiempos de Wine sin gráfica: valen para comparar, no como medida.
- [x] El log dice cada 10 s cuánto tarda la gráfica en cada paso (`[gpu-passes]`), para comparar Direct3D 11 y Vulkan en el PC de Néstor.
- [x] Criterio: con el mismo perfil y tamaño de ventana, Direct3D 11 no tarda más que Vulkan. Medido por Néstor en Quality a 4K: 28,6 ms con Direct3D 11 y 41,7 ms con Vulkan. Es una sola medida de cada uno y el reloj de la gráfica varía.
- [x] FSRCNNX8 en menos pasos (`gui/src/fsrcnnx.cpp`): en el log de Néstor se llevaba 29 de los 41 ms de cada fotograma. Son los mismos cálculos en *compute shaders*, con cuatro píxeles a la vez y convoluciones de Winograd: 6 pasos en lugar de 14. La imagen es la misma: en una ventana de 3840x2053, ningún color cambia más de 1,2 niveles de 255 por calcular con 16 bits, y se parece a la original tanto como antes (25,99 dB frente a 26,00). Si la gráfica no puede con ellos o fallan, se usa el shader de mpv de antes.
- [x] FSR, SGSR y FSRCNNX16 ya no estiran la imagen dos veces cuando el decodificador entrega texturas con relleno (`gui/src/lumacrop.cpp`): FFmpeg alinea el H.265 de Direct3D 11 a 128 líneas y esos shaders daban el tamaño de la ventana a la textura entera, no a la imagen.
- [x] La capa de la interfaz no se dibuja mientras no hay nada en pantalla: 0,9 ms por fotograma en el log de Néstor, en todos los perfiles.
- [x] Medido por Néstor con esa versión, Quality con Direct3D 11 a 4K: 22–23 ms por fotograma y unos 28 fps. Mejor que los 28,6 de antes, pero no llega a 60 fps: el reescalador solo se lleva 15 ms.
- [x] Reescalador propio para Quality, VeloxSR (`gui/src/veloxsr.cpp`): una red pequeña entrenada con vídeo comprimido como el de la consola, que trabaja con bloques de 2×2 píxeles. Según el compilador de AMD pide la cuarta parte de ciclos que FSRCNNX8; los milisegundos de verdad están por medir. En las escenas de juegos de prueba, comprimidas a unos 8,5 Mbps, deja una imagen más nítida (el 87 % del detalle fino del original frente al 72 %), y a cambio se aparta algo más del original punto a punto (29,6 dB frente a 30,4). FSRCNNX sigue en Custom, y es el que se usa si la gráfica no puede con VeloxSR. Cómo se entrena y con qué imágenes: `scripts/upscaler/README.md`.
- [x] El color ya no pasa por un filtro propio en Quality: se calcula cómo sigue a la luma alrededor de cada punto y se aplica a la luma ampliada, dentro del último paso. Son dos pasadas menos a 4K y los bordes de color caen donde los de la imagen.
- [x] La capa de la interfaz solo se dibuja donde hay algo. Con las métricas puestas costaba 1 ms por fotograma en el log de Néstor, porque se mezclaba en toda la pantalla.
- [x] Medido por Néstor con VeloxSR, Quality con Direct3D 11 en la ventana maximizada a 4K (media hora): de 11,5 a 15,5 ms por fotograma y 34 fps de media (de 30 a 55). Va fluido y se ve bien, según él, pero no llega. De ahí salen cuatro cosas:
  - El último paso del reescalador tardaba 6,6 ms y no los 1,2 calculados: escribía cada píxel en una línea de memoria distinta, y el compilador no cuenta eso.
  - La gráfica salta entre dos estados, 11 y 15 ms por fotograma, casi sin valores intermedios. A 15 se queda en 30 fps: con un solo fotograma en espera ya no llega a tiempo a cada refresco. Al mostrar menos fotogramas trabaja menos, baja su frecuencia y se queda en el estado lento.
  - A 11 ms había tramos con 55 fps y otros con 34. Eso no lo explica la gráfica; sí un fallo al repartir los fotogramas con Direct3D 11 (el punto siguiente), que sale igual con el vídeo de prueba. Vulkan no lo tenía.
- [x] Con Direct3D 11 y vsync ya no se vuelve a presentar el fotograma anterior cuando el nuevo se retrasa un poco: ocupaba un refresco y luego había que tirar uno nuevo. Con el vídeo de prueba y llegadas irregulares de hasta 8 ms: de 45 a 60 fps, de 147 fotogramas tirados cada 10 s a 1, y 4,7 ms menos de latencia media (5,4 en el percentil 95). El log lo cuenta en `repeated=`.
- [x] El último paso de VeloxSR junta los píxeles en la memoria del grupo y escribe de 8 en 8 los que son vecinos. La imagen es idéntica bit a bit con Vulkan y con Direct3D 11. En el PC de Néstor pasa de 6,6 a 1,95 ms.
- [x] El log dice el modo de energía de Windows (`[power]`) y, con Direct3D 11, si Windows copia la ventana antes de sacarla (`[present] composition=`): las dos cosas cambian lo que tarda la gráfica. El aviso «Too heavy» ya no dice que haya 16,7 ms para cada fotograma.
- [x] Medido por Néstor con esos cambios, Quality con Direct3D 11 a pantalla completa en 4K (42 minutos): «ahora va perfecto». Antes y ahora: de 34 a 55 fps de media, de 14 a 9,8 ms de gráfica por fotograma, del 42 al 7 % de fotogramas tirados y de 10,9 a 8,4 ms de latencia media en el PC (el percentil 95, de 20,1 a 18,7). A pantalla completa Windows saca la imagen sin copiarla (`composition=overlay`).
- [x] Criterio: a 4K la gráfica tarda menos de 11 ms por fotograma y no vuelve al estado lento. En el peor tramo de 10 s, 10,9 ms.
- [ ] Criterio: 60 fps fijos en Quality. Se queda en 55 de media, entre 47 y 60 según el tramo de 10 s. Lo que falta no es la gráfica: los fotogramas se pierden a rachas que se repiten cada unos 20 s, lo que encaja con que la consola y el monitor no van exactamente al mismo ritmo. En la simulación, evitar casi todas cuesta 1 ms más de latencia media. Como manda la latencia, se queda así salvo que Néstor pida lo contrario.
- [ ] Criterio, pendiente de medir por Néstor: la latencia no cambia con la interfaz nueva. Probada con teclado; falta con un mando de verdad.

### 6. Mac con Metal y MetalFX (aplazada)
Aplazada por decisión de Néstor (23 dic 2026): de momento solo Windows. No empezarla sin que lo pida.
- [ ] Renderizador Metal propio (libplacebo no tiene backend Metal), MetalFX espacial y VideoToolbox.

## Reglas

- Licencia AGPL-3.0: el fork es abierto; si se distribuye, se publica el código.
- No usar ni descompilar PX Play (su EULA lo prohíbe); solo sus notas públicas como referencia.
- No añadir marcas ni recursos de Sony.
- Nada de generación de fotogramas: añade al menos un fotograma de retraso.
