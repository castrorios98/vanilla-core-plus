# FIX-001 — SilentPatch: precisión del reloj de juego a más de 1000 FPS

**Estado:** CANDIDATO PORTABLE EJECUTADO E INTEGRADO EN `vcp_core`. No es un hook, no lee memoria del juego, no está llamado desde el ASI y no se probó en GTA. No acredita ninguna firma ni permite aún retirar SilentPatch.

## 1. Fuente y licencia fijadas

| Dato | Valor |
| --- | --- |
| Repositorio | [`CookiePLMonster/SilentPatch`](https://github.com/CookiePLMonster/SilentPatch) |
| Commit de referencia | `74976544adc196fa664831ddc59778e684cf6af0` (2026-09-01) |
| Licencia | MIT. El proyecto pasó a código abierto bajo MIT el 2024-10-25 ([anuncio](https://cookieplmonster.github.io/2024/10/25/silentpatch-goes-open-source)); GitHub lo declara MIT. |
| Archivo citado | [`CHANGELOG-SA.md`](https://github.com/CookiePLMonster/SilentPatch/blob/74976544adc196fa664831ddc59778e684cf6af0/CHANGELOG-SA.md) |
| Entrada | “Game timers now tick more accurately, making them not freeze if the framerate exceeds 1000 frames per second; in other words, this fixes occasional freezes on fadeouts if playing with the Frame Limiter off.” |

La entrada **no** lleva el marcador ➕ que el changelog usa para “1.0, Steam y RGL”; por tanto la corrección documentada corresponde a la versión **1.0**, que es el objetivo del proyecto. Es una corrección de motor (tiempo), no de misión ni de contenido.

**Reutilización:** no se copió código. La licencia MIT permitiría reutilizarlo con aviso, pero aquí se implementó un modelo independiente a partir del comportamiento documentado; no se leyó ni trasladó la implementación upstream. Sin direcciones, firmas ni hooks.

## 2. Causa y reproducción del defecto

Los contadores de tiempo del juego suman milisegundos **enteros** por frame. Por encima de 1000 FPS el delta de un frame es menor que 1 ms, la conversión trunca a cero **en cada frame** y el contador deja de avanzar: es el cierre congelado en fundidos descrito, con el Frame Limiter desactivado.

El defecto se reproduce en `tests/fix001_tests.cpp` (T01) sin memoria del juego:

| Escenario | Contador vanilla (truncado) | `vcp::GameClock` |
| --- | ---: | ---: |
| 2500 frames a 2500 FPS (0.4 ms/frame) | **0 ms (congelado)** | **1000 ms** |

La causa se deriva del síntoma documentado y de la aritmética del truncamiento; **no** se verificó leyendo el ejecutable 1.0 US. La afirmación es del modelo, no del binario.

## 3. Corrección independiente

| Archivo | Contenido |
| --- | --- |
| `include/vcp/game_timer.hpp` | `GameClock`, estados y techo de saturación. |
| `src/game_timer.cpp` | Acumulación de milisegundos enteros + residuo fraccionario; sin `assert`. |
| `tests/fix001_tests.cpp` | 10 suites, comprobaciones activas con `NDEBUG`. |
| `CMakeLists.txt` | `src/game_timer.cpp` en `vcp_core`; objetivo `vcp_fix001_tests`. |

Decisiones:

- **Residuo conservado.** `whole_ms()` avanza con el suelo del total y el resto sub-milisegundo se guarda; el total depende del tiempo transcurrido, no del número de frames.
- **Sin retroceso.** Un paso no finito, infinito o negativo se rechaza (`NotFinite`/`Negative`) **sin mutar** el estado (T05). Un desbordamiento satura en `2^52` ms y devuelve `Saturated`; el reloj nunca envuelve ni disminuye (T06).
- **Exactitud doble.** El techo se mantiene por debajo de `2^53` para que `whole + residuo` sea exacto en `double`.
- **Períodos completos.** `completedPeriods(period, out)` devuelve `false` para períodos no finitos o ≤ 0 sin escribir la salida (T08).
- **Nada activado.** El módulo se enlaza en `vcp_core`, pero `asi_entry.cpp` no lo incluye ni lo llama.

## 4. Pruebas reales (Release, comprobaciones activas)

Entorno: `g++ 13.3.0` (WSL Ubuntu 24.04), `-O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror`, CMake 3.28.3.

```text
CONFIGURE_EXIT=0  BUILD_EXIT=0
FIX-001: ok - 1035404 checks, 0 failed
RUN_EXIT=0
```

| Suite | Qué fija |
| --- | --- |
| T01 | Defecto vanilla reproducido (0 ms) y corrección a 1000 ms. |
| T02 | 30/40/60/120/1000/2000/2500 FPS: un segundo = 1000 ms. |
| T03 | Residuo sub-milisegundo: 2000×0.25 ms = 500 ms; 10⁶×0.001 ms = 1000 ms. |
| T04 | 4 s a 2500 FPS = 4000 ms y 4 períodos de 1 s. |
| T05 | Rechazo de NaN/±inf/negativo sin mutación; delta 0 es válido. |
| T06 | Saturación monótona, sin envolver. |
| T07 | `reset` deja el reloj limpio. |
| T08 | Períodos completos y rechazo de períodos inválidos sin escribir la salida. |
| T09 | 30/60/2500 FPS: 10 períodos de 100 ms en un segundo. |
| T10 | 5000 muestras mezcladas: 52 rechazos, reloj monótono, total exacto. |

La primera compilación no falló; T02 usa tolerancia 1e-6 por la representación de `1000.0 / rate`, no por deriva del modelo.

## 5. Límites explícitos

- **Sin GTA ni Win32 x86.** Solo g++/Linux; no hay MSVC `/W4 /WX` ni PE32/i386.
- **Sin verificación del binario.** No se confirmó el tipo exacto del contador nativo, su tamaño ni el punto de hook. El modelo usa 64 bits y saturación; el juego real usa un contador de 32 bits que también puede desbordar tras ~49 días de uptime.
- **No decide política.** El módulo calcula el reloj; no sustituye `CTimer` ni cambia fundidos, misiones o guardado.
- **No sustituye a SilentPatch.** Cubre un solo comportamiento documentado de una lista muy amplia.

## 6. Siguiente paso

Tras las puertas 1–5 del [protocolo](PROTOCOLO_VALIDACION_PRE_GTA.md): localizar el contador y los puntos de hook en el ejecutable 1.0 US autorizado, verificar el tipo real y añadir un adaptador desactivado por defecto con reversión.
