# Probar la versión de Windows desde Linux

El entorno en la nube no tiene Windows, gráfica ni consola, pero sí puede compilar el `.exe` con
clang y las librerías de MSYS2, abrirlo con Wine y DXVK (Direct3D 11 sobre Vulkan por CPU) y
reproducir un vídeo como si lo enviara la consola. Sirve para comprobar que cada renderizador,
reescalador y pantalla funciona, **no para medir latencia**: todo lo dibuja la CPU. Tampoco prueba
la decodificación por hardware, HDR en una pantalla real ni un mando.

La compilación que se entrega sigue siendo la de `.github/workflows/build-windows-x86.yml`
(clang-cl y vcpkg); esta es solo para comprobar cambios en segundos.

## Preparar el entorno (una vez, unos 3 GB)

Paquetes del sistema: `wine64 mingw-w64 ninja-build xdotool imagemagick mesa-vulkan-drivers
xserver-xorg-core xserver-xorg-video-dummy x11-xserver-utils ffmpeg`.

```bash
export WINENV=/ruta/fuera/del/repo DEV=$PWD/scripts/dev
mkdir -p $WINENV/db $WINENV/dxvk $WINENV/home && cd $WINENV

# Librerías de Windows
curl -s https://repo.msys2.org/mingw/ucrt64/ucrt64.db | tar -x --zstd -C db
python3 $DEV/getpkgs.py qt6-base qt6-declarative qt6-svg ffmpeg libplacebo curl json-c miniupnpc \
  opus speexdsp libevent fftw vulkan-loader vulkan-headers openssl shaderc spirv-cross fast_float \
  gcc hidapi sdl2-compat sdl3
sed -i "s#/ucrt64#$WINENV/root/ucrt64#g" $(grep -l "/ucrt64" root/ucrt64/lib/pkgconfig/*.pc)

# clang 21 o posterior, y las herramientas de Qt para Linux de la misma versión que la librería
curl -sL https://github.com/mamba-org/micromamba-releases/releases/latest/download/micromamba-linux-64 -o micromamba
chmod +x micromamba
MAMBA_ROOT_PREFIX=$WINENV/mamba ./micromamba create -y -q -p $WINENV/llvm -c conda-forge "clang>=21" "clangxx>=21" "lld>=21"
python3 -m venv aqt && ./aqt/bin/pip -q install aqtinstall
./aqt/bin/aqt install-qt linux desktop 6.12.1 linux_gcc_64 -O qthost --archives qtbase qtdeclarative qtsvg icu qttools

# Direct3D 11 sobre Vulkan
curl -sL https://github.com/doitsujin/dxvk/releases/download/v2.4/dxvk-2.4.tar.gz | tar xz -C dxvk --strip-components=1
$DEV/run.sh 100 wineboot -i
cp dxvk/x64/{d3d11,dxgi}.dll home/.wine/drive_c/windows/system32/
```

La versión de `qthost` tiene que ser la misma que la de `qt6-base` descargada
(`toolchain.cmake` la nombra). La versión publicada de aqtinstall puede no conocer aún la última de
Qt; en ese caso hay que instalarla desde su repositorio de GitHub.

## Compilar

```bash
export PKG_CONFIG_LIBDIR=$WINENV/root/ucrt64/lib/pkgconfig PKG_CONFIG_PATH=
cmake -S . -B $WINENV/build -G Ninja -DCMAKE_TOOLCHAIN_FILE=$DEV/toolchain.cmake -DCMAKE_BUILD_TYPE=Release \
  -DCHIAKI_ENABLE_CLI=OFF -DCHIAKI_ENABLE_TESTS=OFF -DCHIAKI_ENABLE_STEAMDECK_NATIVE=OFF \
  -DCHIAKI_ENABLE_RENDER_TEST=ON -DPKG_CONFIG_EXECUTABLE=/usr/bin/pkg-config
ninja -C $WINENV/build chiaki
$WINENV/llvm/bin/clang --no-default-config --target=x86_64-w64-mingw32 --sysroot=$WINENV/root/ucrt64 \
  -shared -fuse-ld=lld $DEV/mscms.c -o $WINENV/build/gui/mscms.dll
cp $(find $WINENV/build -name libcpp-steam-tools.dll) $WINENV/build/gui/
```

Junto al `.exe` hace falta también un `d3dcompiler_47.dll` de Microsoft: el de Wine no compila los
shaders de libplacebo. Viene, por ejemplo, dentro del paquete `PyQt5-Qt5` de PyPI para `win_amd64`.

`CHIAKI_ENABLE_RENDER_TEST` está desactivado por defecto y no va en las compilaciones que se entregan.

## Probar

```bash
Xorg :78 -config $DEV/xorg.conf -noreset -logfile $WINENV/xorg.log +extension GLX &
export DISPLAY=:78

# Un vídeo de prueba a 720p y 60 fps
ffmpeg -f lavfi -i testsrc2=s=1280x720:r=60:d=10 -c:v libx264 -bf 0 -g 60 -pix_fmt yuv420p $WINENV/test.h264

# La pantalla de inicio, con tres consolas inventadas
python3 $DEV/fakeconsoles.py &
$DEV/screens.sh /tmp/inicio "1280 720" Right Up Menu

# Una partida con ese vídeo, y su menú
$DEV/setting.sh render_backend d3d11      # o vulkan, u opengl
XENV="CHIAKI_RENDER_TEST_VIDEO=Z:$WINENV/test.h264" \
ARGS="--registkey 12345678 --morning AAAAAAAAAAAAAAAAAAAAAA== stream dummy 127.0.0.1" \
$DEV/screens.sh /tmp/partida "1280 720" ctrl_o+wait2 Down+Right Escape
# CHIAKI_RENDER_TEST_SECONDS=67 la acaba sola. CHIAKI_RENDER_TEST_LOSE=300 cuenta como perdido uno de
# cada 300 fotogramas y CHIAKI_RENDER_TEST_ARRIVAL_US=3000 dice lo que tardan en llegar, para probar
# la sugerencia de bitrate (setting.sh bitrate_suggestion true)
# CHIAKI_RENDER_TEST_D3D11=1 entrega los fotogramas como el decodificador de Direct3D 11: en texturas
# con relleno (1152 líneas para 1080p). Con "copy", en texturas que libplacebo tiene que copiar
# CHIAKI_RENDER_TEST_JITTER_US=8000 retrasa cada fotograma al azar hasta 8 ms, como una red. Para ver si
# se reparten bien, mira frames=, replaced= y repeated= en [latency-summary], en una ventana pequeña
# (480x270) para que dé tiempo a dibujarlos todos sin gráfica
```

El log de cada partida queda en
`$WINENV/home/.wine/drive_c/users/$USER/AppData/Roaming/Chiaki/Chiaki/log`, con las mismas líneas
`[present]`, `[upscaler]` y `[latency-summary]` que en Windows.
