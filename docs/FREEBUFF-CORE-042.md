# FREEBUFF-CORE-042 — Luces lejanas portables (alcance Project2DFX)

**Fecha:** 2026-12-09 · **Rama:** `freebuff/core-042` · **Issue:** [#47](https://github.com/castrorios98/vanilla-core-plus/issues/47)
**Estado:** candidato portable. Sin GTA, sin hooks, sin ASI, sin instalación, sin merge, sin CI pago.

## 1. Base y verificación

| Referencia | SHA | Fecha | Decisión |
| --- | --- | --- | --- |
| `origin/freebuff/core-041` | `2bbd4f39a3aceee466da38f004be704c7a97aa0e` | 2026-12-09 06:46 | **Base elegida**: la punta más reciente y conserva RENDER-001 sin cambios |
| `origin/codex/core-030` | `26504f1` | 2026-12-07 | Compatible con RENDER-001; base anterior |
| `origin/kilo/core-lod-003` | `dd39a25` | 2026-12-06 | **No integrada.** Cambió la API y retiró la suite previa (comentario 7489352292 de #31) |
| `origin/kilo/adh-002` / `adh-003` | `f2433b0` / `0caaa22` | 2026-12-08 | Posteriores en fecha, otro alcance (adherencia); incluyen `tests/lod003_tests.cpp` de LOD-003 |

**Proceso.** Trabajé en un worktree limpio (`build/wt-042`) para no tocar el checkout principal. Durante la preparación ejecuté por error un `git rm --cached .` en el checkout principal de `vanilla-core-plus`; lo revertí con `git reset` en el mismo turno. El árbol quedó limpio y sin cambios perdidos (verificado: `git status` vacío, `HEAD` = `2bbd4f3`).

**API y suite conservadas.** `include/vcp/distant_lights.hpp` y `src/distant_lights.cpp` no se tocaron. RENDER-001 sigue en **388 comprobaciones, 0 fallos** en Release, Debug, x86 Release y ASan/UBSan.

## 2. Revisión ChatGPT de #44–46: qué corregí

No integré las propuestas de Claude literalmente. Punto por punto:

| Revisión | Corrección aplicada |
| --- | --- |
| #44: validar `maxDt` positivo y finito, target binario, enum de política | `valid_fade_params` exige los tres tiempos finitos y > 0; target debe ser exactamente 0 o 1; política desconocida devuelve `false` |
| #44: configuración inválida no debe saltar al target | Un paso rechazado deja `opacity` intacta y devuelve `false`; nunca hay salto |
| #44: saneo de opacidad explícito | NaN → 0, fuera de [0,1] se recorta, documentado |
| #44: equivalencia FPS sólo sin clamp, con tolerancia | Probado 30/40/60 FPS hasta saturación; el clamp se prueba aparte |
| #45: `N=0`/freeHead, sin estado `Retired` explícito | Capacidad 0 rechazada; `SlotState::Retired` existe y nunca se re-admite mientras el llamante siga ofreciendo la luz |
| #45: validar antes de estrechar tipos | `resolve()` comprueba el índice ancho contra `kMaxPool` y contra `capacity` antes de indexar |
| #45: opacidad autoritativa interna | No hay setter: la opacidad la calcula el pool y sólo se lee por `resolve()` |
| #45: identidad de pool/epoch ante reset | `reset()` sube `poolIdentity()` y la generación de cada slot; los handles viejos fallan |
| #45: datos residuales en slot reutilizado | `acquire` limpia el slot y copia geometría nueva; probado |
| #46: truncar contradice invariancia por permutación | **Enumeración completa** de la entrada con inserción acotada; probado con 12 permutaciones aleatorias |
| #46: dedup unión residentes/candidatas | Identidades residentes se excluyen de candidatas y el conjunto elegido deduplica por id |
| #46: excluir identidades Fading | Un saliente no se duplica; si vuelve a ofrecerse, se re-elige su propio slot y la opacidad se invierte |
| #46: empate no debe desplazar al residente | Orden total (score, id); el residente lleva `replace_bonus`, así que el retador debe ser estrictamente mejor |
| #46: pendientes revalidados; `Acquire` fallido no consume cupo | La admisión diferida sólo se registra y se revalida el siguiente frame desde la entrada; sin cupo, no se ocupa slot |
| #46: coste acotado y `O(M*N)` real | Presupuesto `O(count + mejoras × capacity)`; medido y con techo documentado |

## 3. Bloques implementados

### Bloque 1 — Fade por tiempo de simulación (`advance_fade`)

Lineal, con `dt` de tiempo de simulación (nunca reloj de pared). `dt` inválido (NaN, infinito, 0 = pausa, negativo = retroceso) no avanza y devuelve `false`. Paso mayor que `max_dt_s`: `Clamp` lo recorta, `Discard` lo rechaza. Reversión de target a mitad de transición se mueve hacia atrás, sin salto.

### Bloque 2 — Pool fijo (`DistantLightPool`)

- Capacidad 1..256, array fijo; **sin heap por frame** (todo en el objeto).
- Handle = índice + generación; `resolve()` valida antes de indexar; generación en el máximo deja el slot sin reutilizar (fallo cerrado).
- Estados `Free`/`Active`/`Fading`/`Retired`; el presupuesto **total incluye salientes**.
- `retire()` y `retireId()` vacían la opacidad antes de liberar y dejan un veto: mientras el llamante siga ofreciendo esa identidad, no se re-admite. El veto se levanta solo cuando la luz deja de ofrecerse.
- `reset()` sube la identidad del pool y las generaciones.

### Bloque 3 — Selección determinista

- Enumeración completa con inserción acotada: el conjunto es el **top real** de lo examinado, con orden total (score, id).
- Rechazo rápido: un candidato que no supera al peor elegido no toca el conjunto (`O(1)`), lo que mantiene el caso común cerca de `O(count)`.
- Histéresis: el residente es elegible hasta `cull × resident_margin` y su score lleva `replace_bonus`.
- Admisión diferida revalidada; duplicados por identidad colapsan al mejor score.
- Índice hash fijo (512 entradas) reconstruido por frame: la búsqueda por id es `O(1)`, no un recorrido del pool. Sin él, la primera versión costaba 197 µs/frame.

## 4. Resultados reales

Host: WSL2 Ubuntu, g++ 13.3.0, CMake 3.28.3, x86-64. Windows: VS 2022 BuildTools, `-A Win32`, CMake 4.4.4.

| Configuración | Resultado |
| --- | --- |
| Release WSL | CORE-042 **135/135**; RENDER-001 **388/388** |
| Debug WSL | 135/135 y 388/388 |
| ASan + UBSan (RelWithDebInfo, flags manuales) | 135/135, sin informes |
| Windows x86 Release | 135/135 y 388/388 |
| Windows x86 Debug | 135/135 y 388/388 |
| `ctest` Windows x86 Release | **36/38 pasan**; fallan `vcp_hook_ownership_host` y `vcp_traffic_passive_host` |

**Fallos de base, separados.** Las dos pruebas que fallan son las mismas que CORE-041 ya registró en la base `cdf4a89` (`hook_ownership` línea 141, `traffic_passive` línea 100). No toqué sus suites ni las oculté.

### A/B con carga equivalente (`vcp_distant_pool_bench`)

Misma lista de luces y misma cámara en ambas variantes; A = selector sin estado de RENDER-001, B = pool. 2000 luces, capacidad 64, 300 frames.

| FPS | A `avg` | B `avg` | B `p99` | B `max` |
| --- | --- | --- | --- | --- |
| 30 | 4.69 µs | 38.6 µs | 67.4 µs | 78.8 µs |
| 40 | 4.59 µs | 39.3 µs | 74.0 µs | 133.9 µs |
| 60 | 4.89 µs | 39.1 µs | 79.8 µs | 109.5 µs |

Saturación (4000 luces, capacidad 16, 30 FPS): A 13.9 µs, B 127.9 µs, p99 308.8 µs, **max 2551 µs** en una corrida.

Memoria: `sizeof(DistantLightPool)` = 35 088 B (x86-64) / 35 064 B (x86), constante; `sizeof(DistantLightSelector)` = 88 B. Cero asignaciones en `update()`.

**Lectura honesta.** El pool cuesta ~8× el selector sin estado: 39 µs a 2000 luces es **0.12 % de un frame de 33.3 ms**; 128 µs con 4000 luces saturadas es **0.38 %**. No es gratis y no lo presento como gratis. El máximo de 2.55 ms en saturación es un caso real de `O(count × capacity)` y es el mayor riesgo abierto. Estos números son CPU de host; **no son frame time de GTA ni FPS**.

## 5. Project2DFX: fuente, licencia y paridad

| Dato | Valor (verificado 2026-12-09 vía API de GitHub) |
| --- | --- |
| Repositorio | `ThirteenAG/III.VC.SA.IV.Project2DFX` |
| Licencia | **GPL-3.0** (`license` en la raíz) |
| Rama por defecto | `master`, último push 2026-12-04 |
| Reutilización de código | **Ninguna.** GPL-3.0 impide incorporarlo a este proyecto sin cambiar su licencia |

Paridad funcional (según el comportamiento documentado en RENDER-001, no por lectura de su código):

| Función de Project2DFX | Aquí | Estado |
| --- | --- | --- |
| Fade por distancia de luces lejanas | `alpha` por tramo en el selector y opacidad temporal en el pool | Equivalente en intención, fórmula propia |
| LOD por distancia | Etiqueta 0/1/2 | Equivalente como etiqueta; no cambia assets |
| Límite de densidad / presupuesto | Capacidad fija, total con salientes | Equivalente |
| Fade por FOV y recorte lateral | Cull de frustum con dos productos escalares | Equivalente aproximado |
| Simulación de tráfico lejano e impostores | — | **Falta** (fuera de alcance, requiere mundo y assets) |
| Niebla, clima y hora | — | **Falta** |
| Dibujo real (quads, blending, estados RenderWare) | — | **Falta**; no hay adaptador de dibujo |
| Suavizado de entrada/salida por tiempo | Pool con fade temporal | Presente aquí; Project2DFX usa otro esquema |

## 6. Archivos y SHA-256

| Archivo | SHA-256 |
| --- | --- |
| `include/vcp/distant_lights_pool.hpp` (nuevo) | `3b4b7a871ee5664a8754bde4510f82864ad70e9b49b9c62559b0b80bc46d094a` |
| `src/distant_lights_pool.cpp` (nuevo) | `c20e46c0f44ac7bd3ee3c44689e9abb5b4cfcbf1ad8afca3c52aa64aac2b8e56` |
| `tests/distant_pool_tests.cpp` (nuevo) | `94cbcf6dcf95e8eebe807cb58fec00c4c78f4af676d58209d9c213cc04d52640` |
| `tests/distant_pool_bench.cpp` (nuevo) | `ed572861cdcc84fa21fbedcabbaafe9504351e49035020fd95b1f9184d5ebf84` |
| `CMakeLists.txt` | `850f2900dcecc59911a4a231f3dbaef81fd9e33bbf89caff4da3dab9abbdc548` |

`distant_lights.hpp` y `distant_lights.cpp` de RENDER-001: sin cambios.

## 7. Límites

1. **Techo de trabajo real.** El peor caso es `O(count × capacity)`; con 4000 luces y capacidad 64 se midió un máximo de 2.55 ms. Un snapshot incremental con presupuesto explícito sería la siguiente mejora, y entonces sí habría que volver a demostrar invariancia por permutación.
2. **Sin GPU ni GTA.** Nada de esto dibuja ni se midió en la RX 550.
3. **Paridad parcial.** Faltan tráfico lejano, niebla/clima y el adaptador de dibujo.
4. **`sizeof(DistantLightPool)` = 35 KB fijos.** Es memoria constante, pero conviene revisarla si se instancian varias cámaras.
5. **Un solo hilo.** No hay sincronización; el contrato es hilo propietario, como en el resto de Core.
6. **Sin ASan x86.** MSVC no lo soporta en 32 bits; el sanitizer se ejecutó en WSL.

## 8. Pendientes

- Snapshot incremental con presupuesto de trabajo explícito para acotar el peor caso de saturación.
- Adaptador de dibujo por lotes con estados RenderWare restaurados (siguiente paso de RENDER-001).
- Niebla/clima y densidad por hora, si el propietario los quiere.
- Verificación en el ejecutable autorizado antes de cualquier hook.
- Diagnosticar los dos fallos previos de la base, aún abiertos desde CORE-041.

## 9. Estado

Cuatro bloques portables, 135 comprobaciones nuevas, RENDER-001 intacta con 388, Release/Debug x86 y ASan/UBSan verdes, A/B medido con carga igual. No se declara paridad completa con Project2DFX, ni rendimiento en GTA, ni mod terminado.
