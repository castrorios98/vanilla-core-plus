# FPS-001 — corrección temporal independiente (Framerate Vigilante)

**Estado:** CANDIDATO PORTABLE EJECUTADO E INTEGRADO EN `vcp_core`. No es un hook, no está conectado al ASI, no se probó en GTA y no acredita ninguna firma binaria.

**Actualización 2026-12-05:** se añadió el segundo comportamiento independiente (decaimiento exponencial) y la corrección pasó de compilarse solo para su prueba a formar parte de la biblioteca `vcp_core`. Sigue sin invocarse desde `asi_entry.cpp`. Es la primera corrección independiente del objetivo principal de Core Plus (sustituir funcionalidad de mods externos), acotada a un solo comportamiento documentado.

## 1. Fuente y licencia fijadas

| Dato | Valor |
| --- | --- |
| Repositorio | [`GTAmodding/FramerateVigilante`](https://github.com/GTAmodding/FramerateVigilante) |
| Commit fijado | `5f8191f7308e1d7623768b396f867a8a2cccf27d` (2026-10-01) |
| Licencia | MIT, `Copyright (c) 2023 GTA modding` (`LICENSE`, SHA-256 `c136cdc9179671ca411338077e7413165e90f0590732fdc3ee0dcef6d344b327`) |
| Archivo de referencia | `FramerateVigilante/FramerateVigilante.cpp`, SHA-256 `c0f81e06f2f5ab536043626f4bd2e0fa5c2039bcfab7944d6a176a06627df9b5` |
| Autores | ThirteenAG y Junior_Djjr (readme y GTAForums) |

El commit coincide con el ya fijado en [`docs/research-001-upstream-audit.md`](https://github.com/castrorios98/vanilla-core-plus/blob/research-001/docs/research-001-upstream-audit.md) (rama `research-001`), que ya cubrió la licencia. **No se repite esa auditoría**: este documento añade el código candidato y su evidencia de ejecución, no otro informe de licencias.

Reutilización: MIT permite reutilizar con aviso, pero **no se copió código**. La implementación es independiente en estructura, precisión y validación; el upstream solo se cita como referencia de comportamiento.

## 2. Comportamiento documentado seleccionado

De los defectos que el mod documenta públicamente, se elige uno con semántica temporal lineal y verificable de forma determinista:

> "Vehicles stopped too quickly at high FPS" — descripción pública del mod ([libertycity](https://libertycity.net/files/gta-san-andreas/127727-framerate-vigilante-fps-bug-fix.html), [gamemodding](https://gamemodding.com/en/gta-san-andreas/others/78092-framerate-vigilante-fix.html)).

En el código fijado corresponde a `CarSlowDownSpeedFix`:

| Elemento | Archivo:línea (permalink) | Contenido |
| --- | --- | --- |
| Constante de normalización | [`FramerateVigilante.cpp:17`](https://github.com/GTAmodding/FramerateVigilante/blob/5f8191f7308e1d7623768b396f867a8a2cccf27d/FramerateVigilante/FramerateVigilante.cpp#L17) | `constexpr float normalizer = 50.0f / 30.0f;` |
| Equivalencia | [`FramerateVigilante.cpp:18`](https://github.com/GTAmodding/FramerateVigilante/blob/5f8191f7308e1d7623768b396f867a8a2cccf27d/FramerateVigilante/FramerateVigilante.cpp#L18) | `normalizerMult = 0.6f; // 1.6666... to 1.0` — confirma que el paso a 30 FPS es `50/30` y su recíproco es 1.0 |
| Corrección | [`FramerateVigilante.cpp:414-431`](https://github.com/GTAmodding/FramerateVigilante/blob/5f8191f7308e1d7623768b396f867a8a2cccf27d/FramerateVigilante/FramerateVigilante.cpp#L414-L431) | `f = 0.9f * (CTimer::ms_fTimeStep / normalizer)` |
| Sitios de aplicación | [`434-438`](https://github.com/GTAmodding/FramerateVigilante/blob/5f8191f7308e1d7623768b396f867a8a2cccf27d/FramerateVigilante/FramerateVigilante.cpp#L434-L438) | `MakeInline` en `0x6D6E69`, `0x6D6EA8`, `0x6D767F`, `0x6D76AB`, `0x6D76CD` |

Semántica derivada (no ejecutada en el juego): `ms_fTimeStep` vale `50/30` a 30 FPS, de modo que `ms_fTimeStep / normalizer` es **exactamente 1.0 a 30 FPS**, 0.75 a 40 FPS y 0.5 a 60 FPS. Multiplicar la deceleración por ese factor reparte el mismo decremento por segundo entre más frames.

## 3. Corrección independiente

| Archivo | Contenido |
| --- | --- |
| `include/vcp/frame_rate_correction.hpp` | `makeFrameRateScale` y `LinearDeceleration`, sin dependencias de plataforma. |
| `src/frame_rate_correction.cpp` | Implementación en `double`, validación *fail-closed*, sin `assert`. |
| `tests/fps001_tests.cpp` | 11 suites deterministas; comprobaciones activas con `NDEBUG`. |
| `tests/fps001/run_local.sh` | Compilación y ejecución Release y Debug. |
| `tests/fps001/run_cmake.sh` | Configure, build del objetivo y CTest. |
| `CMakeLists.txt` | `src/frame_rate_correction.cpp` dentro de `vcp_core`; `vcp_fps001_tests` lo enlaza (una sola implementación). |

Decisiones de diseño:

- **Escala exacta en la referencia.** `makeFrameRateScale(50/30).scale == 1.0` se comprueba con igualdad exacta, no con tolerancia. A 30 FPS la corrección es un no-op bit a bit frente al cálculo sin corregir (S03, 54 combinaciones de velocidad, decremento y número de frames).
- **Sin clamping silencioso.** Un paso de tiempo no finito, cero, negativo o fuera de la ventana 7.5–240 Hz se rechaza con estado `NotFinite`/`OutOfRange` y escala 0. Un `advance` rechazado no modifica velocidad, distancia, tiempo ni contador (S08).
- **Integración explícita.** `distance` usa la media de velocidad antes/después por el intervalo real; `elapsed` acumula `scale/30` segundos. No se infiere tiempo de un contador de frames.
- **Nada activado.** El módulo se enlaza en `vcp_core`, pero `asi_entry.cpp` no lo llama, no incluye cabeceras del juego y no contiene direcciones, firmas ni `MakeInline`/`MakeJMP`. Enlazar una función que nadie invoca no cambia el comportamiento del juego.

## 4. Resultados reales de ejecución

Entorno: `g++ (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0` en WSL sobre este equipo, con `-std=c++17 -Wall -Wextra -Wpedantic -Werror -Iinclude` (las mismas advertencias que `vcp_enable_warnings` en GCC).

```text
=== BUILD release (-O2 -DNDEBUG) ===
BUILD_RELEASE_EXIT=0
=== BUILD debug (-O0) ===
BUILD_DEBUG_EXIT=0

=== RUN release ===
FPS-001 - frame-rate correction (C++17)
build: NDEBUG defined (Release-style)

frame-rate scale
  S01 reference-normalized scale                         9 checks, 0 failed
reference preservation and framerate independence
fail-closed behavior
long-run stability

FPS-001: ok - 50435 checks, 0 failed
RUN_RELEASE_EXIT=0

=== RUN debug ===
RUN_DEBUG_EXIT=0
FPS-001: ok - 50435 checks, 0 failed

OVERALL_EXIT=0
```

CMake y CTest, con las banderas del proyecto:

```text
CONFIGURE_EXIT=0
BUILD_EXIT=0
1/1 Test #11: vcp_fps001_tests .................   Passed    0.00 sec
100% tests passed, 0 tests failed out of 1
CTEST_EXIT=0
```

### Comportamiento medido por la simulación

Deceleración de referencia `2.0` por frame a 30 FPS, velocidad inicial `100`, un segundo de tiempo de juego:

| Frame rate | Sin corregir (defecto) | Con corrección | Tiempo de parada corregido |
| --- | ---: | ---: | ---: |
| 30 FPS | 40.0 | **40.0** (idéntico bit a bit) | 1.667 s |
| 40 FPS | 20.0 | 40.0 (±1e-9) | 1.667 s ± 1 frame |
| 60 FPS | 0.0 (se detiene antes) | 40.0 (±1e-9) | 1.667 s ± 1 frame |

La tabla reproduce el defecto documentado en el modelo (a 60 FPS el vehículo pierde el triple de velocidad por segundo) y demuestra que la corrección elimina la dependencia preservando la referencia de 30 FPS.

### Cobertura de las suites

| Suite | Qué fija |
| --- | --- |
| S01 | Escala 1.0/0.75/0.5 exacta en 30/40/60 y frecuencia derivada. |
| S02 | Rechazo de NaN, ±inf, cero, negativo y fuera de ventana; bordes aceptados sin clamp. |
| S03 | No-op bit a bit a 30 FPS (54 combinaciones). |
| S04 | Invariancia de un segundo entre 30/40/60. |
| S05 | Reproducción del defecto original y su eliminación. |
| S06 | Tiempo de parada preservado con tolerancia de un frame. |
| S07 | Duraciones fraccionarias (2.5 s): misma velocidad y distancia. |
| S08 | `advance` inválido no muta el estado. |
| S09 | `configure`/`reset` rechazan entradas no finitas o negativas. |
| S10 | 10 000 frames monótonos, sin negativos y con parada en el frame exacto. |
| S11 | 100 000 frames sin deriva frente al valor analítico. |
| S12 | Decaimiento exponencial: a 30 FPS idéntico bit a bit a `v *= 0.95`. |
| S13 | Exponencial independiente del framerate: 30/40/60 FPS, 3 s, mismo resultado. |
| S14 | `configure`/`reset`/`advance` del exponencial rechazan entradas inválidas sin mutar el estado. |
| S15 | Invariancia ante flujo de frames irregular (pasos desiguales) en ambos modelos. |

Las comprobaciones no dependen de `assert`: la macro cuenta e informa siempre, y el binario verifica en ejecución (bajo `NDEBUG`) que una condición falsa se cuenta. Un fallo real se detectó así durante el desarrollo: la primera ejecución dio 3 fallos por oráculos incorrectos en S10/S11 (el reloj seguía avanzando tras la parada y faltaba el factor de 30 referencias/segundo), se corrigieron las expectativas y se repitió la suite completa.

## 5. Límites explícitos

- **Sin hook ni firma acreditada.** No se copió ni se inventó ninguna firma de función del juego. Los sitios `0x6D6E69` etc. se citan solo como evidencia de la fuente; no se usan.
- **Sin GTA y sin Win32 x86.** Solo g++/Linux. No hay MSVC `/W4 /WX`, ni PE32/i386, ni prueba de misión o guardado.
- **Sin validación física.** El modelo es una deceleración lineal; no se verificó contra la física real de `CVehicle` ni contra el valor exacto de `ms_fTimeStep` en el ejecutable. La unidad `50/30` se deriva de la constante y el comentario del upstream, no de bytes del binario.
- **Un solo comportamiento.** El mod corrige decenas de casos (natación, flotabilidad, rotores, puertas, emisiones por frame). Aquí se implementa únicamente la deceleración de vehículos.
- **No sustituye al mod todavía.** Sin los sitios verificados por build, el módulo no puede activarse; retirar Framerate Vigilante hoy dejaría los demás defectos sin cubrir.

## 6. Siguientes pasos

1. Verificar en el ejecutable 1.0 US autorizado el valor y las unidades reales de `ms_fTimeStep`, y los cinco sitios de aplicación, antes de cualquier hook.
2. ~~Un segundo comportamiento con semántica distinta~~ — **hecho:** `vcp::ExponentialDecay` con `0.95^(ts/normalizer)` y suites S12–S14.
3. Compilación Win32 x86 Debug y Release del objetivo de pruebas (no del ASI) y comparación con MSVC.
4. Solo tras las puertas 1–5 del protocolo: adaptador con hook acreditado, desactivado por defecto y con rollback.

## 7. Comprobación a 30, 40 y 60 FPS (evidencia nueva)

Mismo escenario (velocidad 100, decremento 2.0 por frame de referencia), un segundo de tiempo de juego:

| FPS | Lineal sin corregir | Lineal corregido | Exponencial corregido (`0.95`) | Parada incorrecta | Parada corregida |
| --- | ---: | ---: | ---: | --- | --- |
| 30 | 40.0 | **40.0 (bit a bit)** | **0.95^30 · 100 = 21.46** | 1.667 s | 1.667 s |
| 40 | 20.0 | 40.0 (±1e-9) | 0.95^30 · 100 (±1e-9) | 1.667 s | 1.667 s ± 1 frame |
| 60 | 0.0 (paró) | 40.0 (±1e-9) | 0.95^30 · 100 (±1e-9) | 1.667 s | 1.667 s ± 1 frame |

Los dos modelos conservan la referencia de 30 FPS: a 40 y 60 FPS la suma de decrementos del mismo segundo coincide con la del frame de 30 Hz. El exponencial además demuestra que la corrección no depende de una única fórmula.

### Ejecución tras la integración

```text
build release (-O2 -DNDEBUG): EXIT=0   FPS-001: ok - 52107 checks, 0 failed
build debug   (-O0):          EXIT=0   FPS-001: ok - 52107 checks, 0 failed
```

La integración en `vcp_core` se valida con CMake/CTest en WSL (ver sección 8). Si la compilación de `vcp_core` fallara con `/W4 /WX` de MSVC, el candidato no estaría integrado; aquí solo se verificó GCC 13.3 con `-Wall -Wextra -Wpedantic -Werror`.

## 8. Restricciones respetadas

Sin Codex, sin GitHub Actions, sin merge a `main`, sin instalación ni ejecución de GTA, sin hooks y sin cambiar el alcance. El commit usa `[skip ci]`.
