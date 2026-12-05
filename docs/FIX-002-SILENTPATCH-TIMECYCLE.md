# FIX-002 — SilentPatch: iluminación de timecycle por defecto 1.0

**Estado:** CANDIDATO PORTABLE EJECUTADO. No es un hook, no lee memoria del juego, no está llamado desde el ASI y no se probó en GTA. No acredita firma ni permite retirar SilentPatch.

## 1. Fuente y licencia

| Dato | Valor |
| --- | --- |
| Repositorio | [`CookiePLMonster/SilentPatch`](https://github.com/CookiePLMonster/SilentPatch) |
| Commit de referencia | `74976544adc196fa664831ddc59778e684cf6af0` |
| Licencia | MIT (desde 2024-10-25) |
| Entrada del changelog | "If the illumination value is absent from the timecycle file (like on the default PC timecycle), it will now default to 1.0." |

**Reutilización:** no se copió código; modelo independiente a partir del comportamiento documentado. Sin direcciones, firmas ni hooks.

## 2. No duplicación

Se contrastaron `freebuff/core-026..029` y ramas recientes. Ya cubierto y NO repetido aquí: FIX-001 reloj >1000 FPS (game_timer), frame pacing preciso (VIGIL-001), sensibilidad vertical de mira (AIM-001), luces lejanas/LOD (RENDER-001), estado alpha-test (RENDER-002), presupuesto de streaming (MEM-001), scheduler acotado (STREAM-001). La corrección del timecycle no existe en ninguna rama.

## 3. Causa

El lector vanilla de TIMECYC.DAT deja el slot de iluminación por hora **sin inicializar** cuando la columna no está (caso del timecycle PC por defecto): la iluminación depende de memoria residual. La corrección documentada resuelve el valor ausente a `1.0`.

## 4. Implementación independiente

| Archivo | Contenido |
| --- | --- |
| `include/vcp/timecycle_illumination.hpp` | `resolveIllumination`, `resolveIlluminationDocument`, constantes. |
| `src/timecycle_illumination.cpp` | Parser puro de líneas: columnas separadas por espacios/tabuladores, comentario `#`/`;`, CRLF tolerado; columna 12 (índice 11) = iluminación. |
| `tests/fix002_tests.cpp` | 10 suites, 47 comprobaciones activas con `NDEBUG`. |
| `CMakeLists.txt` | `src/timecycle_illumination.cpp` en `vcp_core`; objetivo `vcp_fix002_tests`. |

Decisiones:
- Valor ausente, columna no numérica o no finita → default `1.0` (nunca se propaga basura).
- Valores explícitos finitos se respetan sin clamp (negativos y >1 incluidos).
- Líneas en blanco y comentarios nunca producen valor; en documento gana la última línea de datos.
- Nada activado: `asi_entry.cpp` no lo incluye ni lo llama.

## 5. Pruebas reales (Release)

Entorno: `g++ 13.3.0` (WSL Ubuntu 24.04), `-O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror`, CMake 4.4.4.

```text
CFG_EXIT=0  BUILD_EXIT=0
FIX-002: ok - 47 checks, 0 failed
ctest: 100% tests passed, 0 failed out of 22 (incluye vcp_fix001_tests y vcp_fix002_tests)
```

| Suite | Qué fija |
| --- | --- |
| T01 | Valor explícito presente se conserva (0.65). |
| T02 | Columna ausente (líneas de 11, 4 y 1 columnas) → 1.0 (defecto vanilla reproducido a nivel modelo). |
| T03 | Blanco/comentarios no producen valor. |
| T04 | CRLF y espacios finales tolerados. |
| T05 | Columna corrupta ("banana", "0.5x", extra columns) → 1.0, sin propagar basura. |
| T06/T07 | Agregación por documento; documento sin datos no reporta valor. |
| T08 | Sin clamp de valores explícitos (-0.25, 12.5). |
| T09/T10 | Constantes y variantes de espaciado. |

## 6. Límites

- La causa se deriva del síntoma documentado upstream, no de la lectura del binario 1.0 US.
- Beneficio esperado: iluminación definida y estable con el timecycle PC por defecto; costo nulo a 30 FPS.
- Siguiente paso: admisión vía protocolo pre-GTA; nada se activa sin firma acreditada.
