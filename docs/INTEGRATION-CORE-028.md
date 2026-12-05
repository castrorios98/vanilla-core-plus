# CORE-028 — integración de FPS-001, FIX-001, MEM-001 y LIMIT-001

**Estado:** ADAPTADORES PORTABLES Y CONFIGURACIÓN EJECUTADOS. Siguen **desactivados por defecto**, no instalan hooks y no se probaron en GTA. Un modo `active` sin perfil acreditado queda `Blocked` y no calcula nada.

## 1. Qué se integró

| Pieza | Archivo | Función |
| --- | --- | --- |
| Adaptadores | `include/vcp/module_adapters.hpp`, `src/module_adapters.cpp` | Puntos de entrada portables para los cuatro módulos, con puerta de acreditación. |
| Configuración | `include/vcp/config.hpp`, `src/config.cpp` | Secciones `[FrameRate]`, `[Streaming]` y `[Limits]` en el **mismo** parser; nuevo módulo `GameTimer` en `[Modules]`. |
| Ejemplo | `VanillaCorePlus.ini.example` | Todo desactivado, con los nuevos valores documentados. |
| Pruebas | `tests/adapter_tests.cpp` | Lectura, validación, valores predeterminados y gating. |

No se creó un segundo sistema de configuración ni un segundo modelo de presupuesto: el parser valida `[Streaming]` con `planStreamingBudget` y `[Limits]` con `CapacityLimit`, exactamente los módulos de CORE-027.

## 2. Modelo de activación

```text
mode == disabled                  -> Disabled (inerte)
mode != disabled, sin acreditación -> Blocked  (inerte: no calcula nada)
mode == diagnostic, acreditado     -> Prepared (no muta)
mode == active, acreditado         -> Active   (calcula valores; sigue sin hook)
```

- La acreditación exige `accredited == true` **y** `profile_id != 0`; un perfil sin identidad no acredita.
- `hooks_installed` es siempre `false`: esta capa no tiene mecanismo de hook.
- Perder la acreditación detiene el cálculo sin reiniciar el reloj ni revertir estado ya calculado.

## 3. Configuración (schema 1, secciones opcionales)

| Sección | Clave | Predeterminado | Rango / valores |
| --- | --- | --- | --- |
| `[Modules]` | `GameTimer` | `disabled` | `disabled`/`diagnostic`/`active` |
| `[FrameRate]` | `ReferenceFps` | `30` | solo `30` (la corrección está normalizada) |
| | `PerFrameDeceleration` | `0.9` | `0.01`–`10` |
| | `Model` | `linear` | `linear`/`exponential` |
| `[Streaming]` | `InstalledRamMiB` | `2048` | `512`–`16384` |
| | `ReservedMiB` | `768` | `0`–`16384`, menor que la RAM |
| | `AddressSpaceMiB` | `2048` | `1024`–`3072` |
| | `StreamingSharePercent` | `60` | `1`–`100`, validado por el presupuesto |
| | `MinimumStreamingMiB` | `96` | `0`–`2048`, validado por el presupuesto |
| `[Limits]` | `OriginalCapacity` | `0` | `1`–`10 000 000` |
| | `RequestedCapacity` | `0` | `>= OriginalCapacity` |
| | `ElementSizeBytes` | `0` | `1`–`4096` |
| | `AvailableBytes` | `0` | `0`–`2^40` |

El esquema sigue siendo **1** porque las secciones son opcionales: un INI antiguo sigue siendo válido y conserva los valores predeterminados. Los valores inválidos se rechazan con línea, nunca se recortan silenciosamente.

## 4. Pruebas reales (Release, comprobaciones activas)

Entorno: `g++ 13.3.0` (WSL Ubuntu 24.04), `-O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror`, CMake 3.28.3.

```text
CONFIGURE_EXIT=0  BUILD_EXIT=0
CORE-028: ok - 2621 checks, 0 failed
```

| Suite | Qué fija |
| --- | --- |
| A01 | Todo desactivado por defecto: sin escala, sin reloj, sin presupuesto, sin expansión. |
| A02 | `active` sin acreditación → `Blocked`; cero cálculos y cero llamadas al asignador. |
| A03 | Acreditación con `profile_id = 0` → `Blocked`. |
| A04 | Con acreditación sintética: escalas 1.0/0.75/0.5 a 30/40/60 FPS, 2500 frames a 2500 FPS = 1000 ms, presupuesto 768/512 MiB y expansión de 1 600 000 B. |
| A05 | `diagnostic` acreditado → `Prepared`, sin cálculo; el resto de módulos sigue activo. |
| A06 | Independencia: activar FramePacing no activa reloj, streaming ni límites. |
| A07 | INI completo con CRLF y comentarios: valores, modos y comportamiento a través de los adaptadores. |
| A08 | INI mínimo: valores predeterminados del esquema y de los cuatro módulos. |
| A09 | 18 configuraciones inválidas: sección/clave desconocida, duplicados, referencia distinta de 30, share 5 %, RAM/reserva incoherentes, capacidad 0, petición menor que la original, elemento 0, `AvailableBytes` fuera de rango, esquema 2. |
| A10 | Reconfiguración: perder acreditación o desactivar detiene el cálculo y no reinicia el reloj. |

## 5. Compatibilidad Win32 x86

- El código nuevo es C++17 portable: sin APIs de plataforma, sin suposiciones de tamaño de puntero, sin ensamblador y sin llamadas al ejecutable.
- El camino CMake de Win32 (`-A Win32`, `.asi`) no se modificó; los objetivos nuevos son estáticos y solo requieren `BUILD_TESTING`.
- **No se compiló con MSVC ni en Win32 x86**: en este host solo hay `g++`/Linux. No se afirma `/W4 /WX`, PE32/i386 ni enlace del ASI.

## 6. Límites y bloqueos

- **No son adaptadores nativos.** No localizan funciones, no verifican bytes, no instalan hooks y no modifican memoria. Un adaptador nativo requiere el perfil acreditado que no existe.
- **`OriginalCapacity` es un dato de configuración**, no una capacidad verificada del motor; sin perfil, expandir es solo un cálculo.
- **El INI no se escribe ni recarga en caliente**; se parsea una vez.
- **Sin GTA y sin medición real** de CPU/GPU/RAM/disco. Los costes citados son de las suites portables.
- **Sin MSVC**, como se indica arriba.

## 7. Siguiente paso

Definir el perfil firmado (hash y marcadores) del ejecutable 1.0 US, sustituir la acreditación sintética por la real y escribir el adaptador nativo desactivado por defecto con reversión, empezando por FPS-001 y FIX-001 por ser cálculo puro.
