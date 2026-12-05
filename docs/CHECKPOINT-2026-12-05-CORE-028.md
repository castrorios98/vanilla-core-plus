# Checkpoint 2026-12-05 — CORE-028 (RENDER-001, RENDER-002, integración)

**Rama:** `freebuff/core-028`, creada desde `fd8845f` (`freebuff/core-027`). Sin fusión a `main`.
**Sin Codex, sin GitHub Actions remotas, sin GTA, sin hooks.** Todos los commits llevan `[skip ci]`.

Verificado antes de empezar: no existían commits posteriores a `fd8845f` en `freebuff/core-027` ni en `main` (`eec76a1`). El único material VIS previo es `docs/vis-002-project2dfx.md` en `origin/vis-002` (`fcd4bca`), leído y usado como referencia.

## Entregas

| Bloque | Commit | Entrega | Prueba portable |
| --- | --- | --- | --- |
| RENDER-001 (#31) | `de7df21` | Selector de luces lejanas con cull por distancia y FOV, fade, LOD y presupuesto; sin asignación ni ordenación. | `vcp_render001_tests`: **388** comprobaciones, 0 fallos; 3,03 ns/luz medidas. |
| RENDER-002 (#32) | `848760d` | Scope de alpha test en dos pasadas con restauración exacta y lista denegada de estados HUD/2D. | `vcp_render002_tests`: **3 092** comprobaciones, 0 fallos. |
| Integración | `044043d` | Adaptadores bloqueados por acreditación, secciones `[FrameRate]`, `[Streaming]`, `[Limits]`, módulo `GameTimer` y INI de ejemplo. | `vcp_adapter_tests`: **2 621** comprobaciones, 0 fallos. |

## Verificación global ejecutada

```text
cmake -S . -B build/wsl -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release   -> 0
cmake --build build/wsl -j4                                              -> 0
ctest --test-dir build/wsl -C Release --output-on-failure                 -> 17/17
```

`g++ 13.3.0` (WSL Ubuntu 24.04), `-Wall -Wextra -Wpedantic -Werror`. No se ejecutó MSVC, ni Win32 x86, ni PE32.

## Beneficios prácticos

- **RENDER-001:** permite decidir qué luces lejanas dibujar con un coste de CPU acotado (3,03 ns/luz, sin `sqrt` para lo descartado), distancia de cull y LOD configurables y un tope de relleno por corona; útil para mantener la estética vanilla sin multiplicar draw calls.
- **RENDER-002:** resuelve el artefacto de alfa de la geometría transparente con dos pasadas y garantiza que el HUD, el radar y el GPS no se vean afectados porque el scope no puede tocar blending, scissor, viewport ni alfa 2D.
- **Integración:** un solo INI valida los cuatro módulos con las mismas comprobaciones que usan en producción, y un `active` sin firma acreditada no calcula nada: no hay activación accidental.

## Candidatos compilados frente a validado en el juego

- **Compilado y probado fuera del juego:** los tres bloques, con las suites reales en Release.
- **Validado dentro del juego:** **nada**. No hay hook, firma, ASI cargado ni prueba de misión, guardado, HUD o frametime real. No se afirma mejora visual ni de rendimiento en GTA.

## Bloqueos concretos

1. **Project2DFX es GPL-3.0 y SkyGfx no tiene licencia detectada.** No se reutilizó ni una línea; los candidatos son implementaciones independientes. Sin licencia no se puede incorporar código de SkyGfx aunque se quisiera.
2. **Sin perfil de ejecutable acreditado.** No hay funciones, bytes ni capacidades verificadas; por eso no existen adaptadores nativos y `OriginalCapacity` es solo configuración.
3. **Sin MSVC ni Win32 x86 en este host.** La compatibilidad es portable (C++17, sin APIs de plataforma), pero no está compilada ni verificada.
4. **RENDER-001 no dibuja y RENDER-002 no usa RenderWare real.** Los backends son propios y simulados.
5. **Sin medición de GPU, HDD ni RAM reales;** las cifras son de CPU del selector.

## Pendientes

- Perfil firmado del ejecutable 1.0 US y adaptador nativo desactivado por defecto con reversión.
- Backend de dibujo por lotes para RENDER-001 y backend `RwRenderStateSet/Get` para RENDER-002.
- Medir coste real por frame y A/B visual (alfa, luces, LOD) antes de retirar cualquier mod.
- Integrar la recarga en caliente del INI y la validación de perfiles de capacidad.
