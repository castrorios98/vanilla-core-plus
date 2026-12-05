# Checkpoint 2026-12-05 — FPS-001, FIX-001, MEM-001, LIMIT-001

**Rama:** `freebuff/core-027`, sin fusión a `main`.
**Base:** `684742d` (CORE-027, que ya contenía el candidato FPS-001 y el delta Police).
**Sin Codex, sin GitHub Actions remotas, sin instalar ni ejecutar GTA, sin hooks.**
Todos los commits usan `[skip ci]`.

## Entregas

| Bloque | Commit | Entrega | Prueba portable |
| --- | --- | --- | --- |
| FPS-001 (#30) | `939b8e2` | Segundo comportamiento temporal (exponencial `0.95^(ts/normalizer)`), invariancia ante jitter y corrección integrada en `vcp_core`. | `vcp_fps001_tests`: **52 107** comprobaciones, 0 fallos, Release y Debug. |
| FIX-001 (#27) | `41322b4` | Reloj de juego con residuo sub-milisegundo; no se congela por encima de 1000 FPS; satura sin retroceder. | `vcp_fix001_tests`: **1 035 404** comprobaciones, 0 fallos, Release. |
| MEM-001 (#28) | `d61111e` | Presupuesto de streaming configurable con unidades, límites, no-overcommit y techos 1024/2048 MB. | `vcp_mem001_tests`: **595** comprobaciones, 0 fallos. |
| LIMIT-001 (#29) | `7217ddd` | Mecanismo de capacidad reversible con asignador inyectado y pool sintético. | `vcp_limit001_tests`: **120** comprobaciones, 0 fallos. |

## Verificación global ejecutada

```text
cmake -S . -B build/wsl -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release   -> 0
cmake --build build/wsl -j4                                              -> 0
ctest --test-dir build/wsl -C Release --output-on-failure                 -> 14/14
```

Compilador: `g++ 13.3.0` (WSL Ubuntu 24.04), `-Wall -Wextra -Wpedantic -Werror`.
No se ejecutó MSVC `/W4 /WX`, ni Win32 x86, ni PE32.

## Candidatos compilados frente a funcionalidades validadas en el juego

- **Compilado y probado fuera del juego:** los cuatro bloques. Las suites se ejecutaron de verdad en Release con comprobaciones activas (sin `assert`).
- **Validado dentro del juego:** **nada**. No hay hook, no hay firma acreditada, no se cargó el ASI en GTA y no se probaron misiones, guardados, interiores ni transiciones. Ninguna afirmación de rendimiento o compatibilidad en juego está respaldada.

## Bloqueos concretos

1. **Sin perfil de ejecutable acreditado.** No se pueden fijar `ms_fTimeStep`, el contador nativo del reloj, ni la capacidad/tamaño de ningún pool real sin verificar el binario 1.0 US autorizado. Por eso LIMIT-001 usa un pool sintético.
2. **Sin MSVC ni Win32 x86 en este host.** La integración en `vcp_core` se verificó con GCC; `/W4 /WX` y el enlace del ASI x86 siguen pendientes.
3. **Sin adaptadores ni hooks.** Todo el código nuevo es cálculo puro; `asi_entry.cpp` no lo invoca.
4. **MEM-001 sin consumidor.** El presupuesto no está conectado a `CStreaming` ni a una sección `[Streaming]` del INI.
5. **Sin medición en HDD.** No se midieron tiempos de carga, stalls ni RAM/VRAM reales.

## Pendientes

- Elegir consumidores reales y escribir sus perfiles como datos versionados (no como constantes inventadas).
- Añadir secciones de INI versionadas para streaming y límites, con pruebas de parseo.
- Verificar el comportamiento en el ejecutable autorizado y, solo tras las puertas 1–5, preparar adaptadores desactivados por defecto con reversión.
- Ejecutar el protocolo de pruebas en copia respaldada cuando el propietario lo autorice.
