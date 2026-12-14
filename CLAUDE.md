# Notas para Claude

VeloxPlay: proyecto personal de Néstor basado en chiaki-ng. Lee `PLAN.md` antes de empezar: tiene el objetivo, las fases y las casillas de lo que falta. Marca las casillas al terminar cada tarea.

- Idioma de comunicación con el propietario: español.
- `main` = copia de upstream `chiaki-ng/chiaki-ng` (añade el remoto `upstream` si no está); trabaja siempre en ramas propias y cambios pequeños.
- El entorno de desarrollo no puede ejecutar la app (sin Windows, gráfica ni PS5). Comprueba que compila con los workflows de GitHub (`build-windows-x86.yml`) y deja instrucciones claras de qué probar y qué logs devolver.
- Prioridad: latencia (media y percentil 95) por encima de calidad de imagen. Cualquier cambio de imagen o interfaz no debe empeorar la latencia medida.
