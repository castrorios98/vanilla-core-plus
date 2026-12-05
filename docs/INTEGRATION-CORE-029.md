# CORE-029 — integración: streaming, binding nativo y correcciones nuevas

Rama `freebuff/core-029`, desde `ebf5077` (CORE-028). Sin merge a `main`.

## 1. Infraestructura común realmente usada

| Pieza común | Quién la usa en CORE-029 |
| --- | --- |
| `parseConfig` (schema 1, un solo parser) | `STREAM-001` (tres claves en `[Streaming]`), `VIGIL-001` (dos claves en `[FrameRate]`) |
| `planStreamingBudget` | `STREAM-001` recibe el presupuesto ya validado como cota de descarga |
| `SignatureAccreditation` | `NATIVE-001` no admite nada sin acreditación y `profile_id != 0` |
| `ExecutableFingerprint` / `matchesFingerprint` | `NATIVE-001` exige huella coincidente antes de tocar un byte |
| `PatchRegistry` | `NATIVE-001` reserva el rango antes de escribir y lo libera al fallar o revertir |
| `ModuleAdapters` / `AdapterState` | La cadena INI → adaptador → binding se prueba en N08 |
| Tests Release con `VCP_CK` activo bajo `NDEBUG` | Los cuatro objetivos nuevos |

No se creó un segundo parser, un segundo registro de parches ni un segundo modelo de memoria.

## 2. Cambio en infraestructura compartida

`PatchRegistry::release(address, patch_id, owner)` es nuevo. Motivo: `install` reserva antes de verificar y escribir; sin liberación, un fallo dejaba el rango bloqueado para siempre y un `uninstall` correcto no devolvía la propiedad. Las reglas de conflicto (`Duplicate`, `Conflict`, `Full`, `Invalid`) no cambian; el comportamiento previo de CORE-002/CORE-028 se conserva y las suites antiguas siguen pasando.

## 3. Revisión de conflictos entre módulos

| Par | Riesgo | Estado |
| --- | --- | --- |
| `STREAM-001` ↔ `MEM-001` | Doble contabilidad de memoria | **Sin duplicidad:** el scheduler no calcula presupuesto; `evictToBudget` recibe el valor de MEM-001 y descarga hasta el porcentaje configurado. |
| `STREAM-001` ↔ `LIMIT-001` | Ampliar capacidad reduce el espacio disponible | **Documentado:** el objetivo de descarga usa el mismo presupuesto, así que una capacidad mayor deja menos margen; `EvictBelowPercent` (75) reserva el 25 % restante. No hay coordinación automática entre ambos. |
| `STREAM-001` ↔ `FPS-001` | El trabajo de streaming podría alargar el frame y alterar la física | **Independientes:** FPS-001 usa el paso de tiempo del motor; el scheduler solo limita peticiones. No modifica ningún timestamp. |
| `VIGIL-001` ↔ `FPS-001` | Esperar más tiempo cambia el `time step` | **Independientes por diseño:** el pacer devuelve milisegundos de espera; no escribe el paso de tiempo. El consumidor debe seguir midiendo el tiempo real. |
| `RENDER-001` ↔ `RENDER-002` | Estado RenderWare compartido | **Sin solape:** RENDER-001 elige luces; RENDER-002 envuelve alpha-test y restaura el estado previo exacto. |
| `NATIVE-001` ↔ todos | Dos módulos escribiendo los mismos bytes | **Cubierto:** propiedad por rango y por `patch_id`; solape y reutilización de id devuelven `OwnershipConflict`. |
| Cualquiera ↔ SilentPatch/MixSets | Parches ajenos en el mismo sitio | **Parcial:** la verificación de bytes detecta un sitio ya modificado antes de escribir y un cambio ajeno en el rollback, pero no evita que otro mod escriba después. |

## 4. Cobertura de pruebas

```text
cmake -S . -B build/wsl -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release   -> 0
cmake --build build/wsl -j4                                              -> 0
ctest --test-dir build/wsl -C Release --output-on-failure                -> 21/21
```

| Objetivo | Comprobaciones |
| --- | --- |
| `vcp_stream001_tests` | 926 |
| `vcp_native001_tests` | 72 |
| `vcp_framepacing001_tests` | 99 |
| `vcp_aim001_tests` | 55 |

Los 17 objetivos anteriores siguen pasando sin cambios de expectativas.

## 5. Windows x86: impedimento real

- El host solo tiene **WSL x86-64 con g++ 13.3.0**. No hay MSVC, ni MinGW32, ni un toolchain que produzca PE32 x86.
- `-DVCP_BUILD_ASI=ON -A Win32` **no se ha ejecutado**: sin Visual Studio, CMake no puede generar ese generador.
- Por tanto: el ASI, el adaptador de memoria Win32 (`VirtualProtect`, `FlushInstructionCache`) y cualquier hook siguen **sin compilar y sin probar** en la plataforma objetivo.
- No es un problema de código portable: los cuatro módulos nuevos son C++17 estándar y no incluyen cabeceras de Windows.
- Lo que falta es entorno, no permiso: instalar Visual Studio Build Tools con el conjunto x86 y repetir la configuración `-A Win32`.

## 6. Estado de sustitución

| Objetivo | Cobertura real | Sustituible hoy |
| --- | --- | --- |
| SilentPatch | FIX-001 (reloj), AIM-001 (sensibilidad vertical), parte del limitador | **No** |
| Framerate Vigilante | FPS-001 (deceleración de vehículos) + VIGIL-001 (limitador) | **No** |
| MixSets | nada implementado | **No** |
| Open Limit Adjuster | LIMIT-001 (mecanismo reversible, sin capacidad verificada) | **No** |
| Project2DFX | RENDER-001 (selección de luces lejanas) | **No** (GPL-3.0, sin código reutilizado) |
| SkyGfx | RENDER-002 (estado RenderWare) | **No** (sin licencia detectada) |
| Proper Streaming | STREAM-001 (cola, topes, descarga) | **No** (sin Texture Bridge ni Mipmap Streaming) |

Ningún módulo se llama desde `asi_entry.cpp`. La afirmación del README sigue siendo válida: cero hooks, cero memoria del juego.
