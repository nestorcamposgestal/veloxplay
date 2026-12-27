# Notas para Claude

VeloxPlay: proyecto personal de Néstor basado en chiaki-ng. Lee `PLAN.md` antes de empezar: tiene el objetivo, las fases y las casillas de lo que falta. Marca las casillas al terminar cada tarea.

- Idioma de comunicación con el propietario: español.
- `main` = VeloxPlay. Upstream es `chiaki-ng/chiaki-ng` (añade el remoto `upstream` si no está); trabaja siempre en ramas propias y cambios pequeños.
- El entorno de desarrollo no tiene Windows, gráfica ni PS5, pero puede compilar la versión de Windows y abrirla con Wine y un vídeo de prueba: `scripts/dev/README.md`. Úsalo para comprobar cambios de imagen e interfaz, nunca para medir latencia. Comprueba además que compila con los workflows de GitHub (`build-windows-x86.yml`) y deja instrucciones claras de qué probar y qué logs devolver.
- Prioridad: latencia (media y percentil 95) por encima de calidad de imagen. Cualquier cambio de imagen o interfaz no debe empeorar la latencia medida.
