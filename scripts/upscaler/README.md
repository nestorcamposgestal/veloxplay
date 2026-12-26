# Cómo se entrena VeloxSR

VeloxSR es el reescalador del perfil Quality. Es una red pequeña que dobla el tamaño de la imagen y
limpia lo que deja la compresión alrededor de los bordes. La dibuja `gui/src/veloxsr.cpp` con los pesos
de `gui/res/shaders/VeloxSR.txt`, y estos programas son los que hacen esos pesos. No hacen falta para
compilar ni para usar la aplicación.

## Repetirlo

Con `ffmpeg` (con libx265), `curl`, fuentes instaladas (`fc-list`) y un entorno de Python con `torch`,
`numpy` y `pillow`. No hace falta una gráfica: con 4 núcleos son unos 25 minutos, aparte de la descarga.

```bash
python3 scripts/upscaler/material.py /carpeta/fuera/del/repo
```

```bash
python3 scripts/upscaler/pairs.py /carpeta/fuera/del/repo
```

```bash
python3 scripts/upscaler/train.py /carpeta/fuera/del/repo gui/res/shaders/VeloxSR.txt
```

1. `material.py` baja unos 7 GB de imágenes libres.
2. `pairs.py` hace las parejas: la imagen grande y la misma a la mitad de tamaño después de pasar por
   H.265 sin retardo, como la que llega de la consola. A parte de ellas les pone encima textos, líneas y
   marcadores, y una de cada tres es un menú inventado, porque es donde más se nota un reescalador.
3. `train.py` enseña a la red (`network.py`) y escribe los pesos debajo de las líneas de origen que ya
   tiene el archivo, las que empiezan por `#`.

## Decisiones

- **Bloques de 2×2 píxeles.** La red trabaja con una cuarta parte de los puntos, y cada mapa se lee y se
  escribe cuatro veces menos. En una gráfica integrada eso cuesta tanto como los cálculos.
- **Un tercio de los mapas solo se mira en el propio bloque**, no en los de alrededor. Ahorra trabajo y
  apenas se nota en la imagen.
- **12 mapas y dos capas entre ellos.** Con 16 mapas la imagen se ve igual, cada fotograma cuesta más y
  Direct3D tarda un 50 % más en preparar los *shaders* la primera vez.
- **El objetivo es algo más nítido que el original** (`--sharpen`, `--sigma`, `--limit`), con un tope para
  que los bordes no saquen halos. Una red pequeña a la que se le pide el original exacto lo deja blando.
- **Lo que cambia al moverse la imagen se deja como está.** Los bloques caen en otro sitio con cada píxel
  que se mueve la imagen, y el resultado varía un poco (1,3 niveles de 255 de media cuadrática). Se probó a
  penalizarlo en el entrenamiento: desaparece, pero el detalle que se mantiene en movimiento baja del 58 % al
  43 % del original, lo mismo que da FSRCNNX8, y el parpadeo solo de 2,4 a 2,1 niveles (FSRCNNX8, 1,7).
- **Solo dobla la luma.** El color sale de cómo sigue a la luma alrededor de cada punto, sin red.

## Origen de las imágenes

- *Big Buck Bunny* y *Sintel*: © Blender Foundation, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/),
  <https://peach.blender.org> y <https://durian.blender.org>.
- *Elephants Dream*: © Blender Foundation, CC BY, <https://orange.blender.org>.
- Panorámicas de [Poly Haven](https://polyhaven.com), CC0.

No hay imágenes de juegos ni de la consola en el entrenamiento.
