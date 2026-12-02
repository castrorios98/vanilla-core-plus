# Revisión técnica breve — Vanilla Core Plus (2026-12-01, Costa Rica)

Revisor: Claude. Tipo: revisión estática de lectura. Sin cambios de código, sin merges.

## SHA base y alcance

| Rama | SHA |
|---|---|
| main (base de este informe) | `fb4f9e608772c5def3c366212b638425804f9c8d` (7015c6b1 + commit de docs del propietario) |
| core-001 (ancestro común) | `39371637008bbf4a9efe2f3cbafee14ee2042d7e` |
| core-002 | `2310ccec1fa44d7eab154719ac58b038b759ca0a` |
| boot-001 | `21c7b3e63e598bee04b271ab5298c3a2cd55d59f` |
| vis-002 (solo inventario de archivos) | `b91251a542cb64b758335194c6f0626651d499a4` |

**Leído:** README (main); en core-002: `asi_entry.cpp`, `config.cpp/.hpp`, `patch_registry.cpp/.hpp`, `executable_identity.cpp/.hpp`, `frame_time_window.cpp/.hpp`, `log_buffer.cpp`, `CMakeLists.txt`, `tests/core_tests.cpp`; en boot-001: `asi_entry.cpp`, `host_executable_win32.cpp`, `pe_image.cpp`, `patch_registry.cpp`, `log_buffer.cpp/.hpp`, `docs/boot-001.md`; historial de commits de core-002 y boot-001; issues #1 y #7.

**No revisado:** `sha256.cpp`, `config.cpp` de boot-001, tests/smoke test Windows, workflows `.github`, `research-001`, `core-001` como rama, docs de VIS-002, issues #2–#6.

**Limitaciones:** no se compiló ni se ejecutó nada; no se probó GTA SA ni Ultimate ASI Loader. Los resultados de CI citados en `docs/boot-001.md` (Actions 46799819598) son lo que el repositorio declara; no los verifiqué directamente.

## Estado general

- Ninguna rama escribe memoria del proceso: no hay hooks ni parches. El riesgo actual de romper el juego es bajo.
- Falla cerrado: no hay builds aprobados, así que el resultado es siempre `UnrecognizedBuild` y todo queda inerte.
- Inicialización de boot-001 sólida en lo revisado: `InitializeASI` se invoca fuera de `DllMain`, es idempotente por `compare_exchange_strong`, el estado es atómico y el log es acotado. El contrato con Ultimate ASI Loader v10.1.0 está verificado solo contra su código fuente, no en juego (lo declara el propio documento).

## Tres hallazgos prioritarios

### 1. [COMPROBADO · alto] boot-001 y core-002 divergen y el merge puede perder el endurecimiento del registro

Ambas ramas parten de core-001 (`39371637`) y no se contienen entre sí:

- **boot-001** tiene el arranque real (PE32, SHA-256, `InitializeASI`) pero conserva el registro antiguo: `reserve(address, id, owner)` compara solo `claim.address == address`. Dos parches que se solapan sin compartir dirección inicial (p. ej. un salto de 5 bytes en X y un parche en X+2) **no se detectan como conflicto**.
- **core-002** endurece el registro (`reserve(address, length, id, owner)`, solapamiento de rangos, overflow, NUL en identificadores) y el parser INI (commit `1e0bd1fd`), pero su `asi_entry.cpp` sigue inerte (196 bytes, solo `DllMain`).
- La firma de `reserve` cambia (3 → 4 parámetros). Habrá conflictos en `patch_registry.{hpp,cpp}`, `config.*`, `tests/core_tests.cpp`, `CMakeLists.txt` y docs. Si se resuelve tomando la versión de boot-001, el arreglo de solapamiento se pierde sin que ningún test del lado boot-001 lo advierta.

**Mejora simple:** crear una rama de integración desde core-002 y traer los 5 commits de boot-001 posteriores a core-001; en conflictos, conservar registro y parser de core-002; ejecutar ambas suites de CI. No integrar en main sin revisión.

### 2. [COMPROBADO como brecha · riesgo hipotético hasta que existan parches · alto] Seguridad de parches: identidad por archivo, sin verificación de bytes ni reversión

- La huella (SHA-256, timestamp, `SizeOfImage`, checksum) se calcula sobre el **archivo en disco** (`GetModuleFileNameW` + mapeo de solo lectura). `docs/boot-001.md` admite que no autentica la imagen cargada ni los bytes de los sitios de parche. Otro ASI cargado antes (SilentPatch, etc.) puede haber modificado esa memoria.
- El issue #1 pide «validar identidad del ejecutable **y bytes esperados**». Ninguna rama lo implementa: no hay estructura de sitio de parche con bytes esperados.
- `PatchRegistry` solo reserva; no hay `release`, estado aplicado/revertido ni vínculo con verificación. Solo conoce reservas propias; no puede detectar parches de otros mods (el coexistir con SilentPatch/MixSets/OLA sigue siendo un requisito sin mecanismo).

**Mejora simple (antes del primer parche):** definir `PatchSite { address, length, expected_bytes, replacement }`; aplicar solo si (a) la huella coincide, (b) la reserva es `Reserved` y (c) los bytes en memoria coinciden con los esperados; si no, el módulo queda deshabilitado y se registra en el log acotado. Añadir liberación/rollback en el registro.

### 3. [COMPROBADO en código · impacto hipotético · medio] `parseConfig` devuelve una configuración parcial cuando hay error

En `config.cpp`, los módulos se escriben en `result.config` conforme se leen y, ante un error posterior, se hace `return result` con esos valores ya aplicados. Ejemplo: `Streaming = active` seguido de una clave inválida devuelve `error = UnknownKey` pero `config.modules[Streaming] == Active`. Cualquier llamador que lea `config` sin comprobar `error` obtendría módulos activos desde un archivo rechazado, contrario a «fallar cerrado». Los tests actuales validan el código de error, no el contenido de `config` tras el error.

**Mejora simple:** en todo `return` de error, hacer `result.config = Config{}` (defaults seguros) y añadir un test que lo verifique.

## Otros hallazgos menores

- **[COMPROBADO por aritmética, no ejecutado] Umbral de 30 FPS mal calibrado.** `snapshot()` cuenta `sample > 33.333`; un fotograma nominal de 30 FPS dura 1000/30 = 33,3333… ms, que es mayor, así que cada fotograma ideal cuenta como «excedido». El test usa 33.334 y no cubre el caso. Afecta la línea base PERF-001. Corrección: umbral `1000.0 / 30.0` con comparación sin sesgo, o tolerancia explícita documentada.
- **[COMPROBADO] `FrameTimeWindow` no usa `frame_time_window` de la configuración.** La capacidad es fija (`kCapacity = 3600`); el valor 30–3600 del INI se valida pero no tiene efecto.
- **[COMPROBADO · rendimiento] `snapshot()` copia 3600 `double` (28,8 KB) en la pila y ordena todo** para obtener tres percentiles. `nth_element` o un buffer reutilizable evita copia y orden completo. Igual en boot-001: `VcpGetBootstrapLog` copia un `LogSnapshot` de ~21 KB solo para leer el último mensaje; un `latest()` en `BoundedLog` lo evita.
- **[COMPROBADO] `CMakeLists.txt`**: las opciones `/W4 /WX /permissive-` del target ASI son incondicionales, pero `VCP_BUILD_ASI` se activa con `WIN32` (incluye MinGW). Fallaría con compiladores no MSVC. Condicionar por `MSVC`.
- **[HIPOTÉTICO] `noexcept` con `std::mutex`**: `lock()` puede lanzar `std::system_error` y terminaría el proceso. Riesgo muy bajo; documentar o aceptar.
- **[HIPOTÉTICO] Lectura mapeada del ejecutable:** un error de E/S durante la lectura de la vista mapeada produce una excepción estructurada (`EXCEPTION_IN_PAGE_ERROR`) que `noexcept` no captura. Poco probable con un ejecutable local.
- **[HIPOTÉTICO · sin medir] Coste de arranque:** SHA-256 del ejecutable completo (hasta 32 MiB) de forma síncrona en `InitializeASI`, posiblemente notable en HDD. Medir en PERF-001 antes de optimizar.
- **[HIPOTÉTICO] `FrameTimeWindow` no es thread-safe**, a diferencia de `BoundedLog` y `PatchRegistry`. Solo importa si grabación y reporte ocurren en hilos distintos.

## Orden sugerido de trabajo

1. Rama de integración core-002 + boot-001 (hallazgo 1).
2. Fail-closed en `parseConfig` con test (hallazgo 3; cambio de pocas líneas).
3. Corregir umbral de 33,333 ms y cablear o eliminar `FrameTimeWindow` del INI.
4. Diseñar `PatchSite` con bytes esperados y rollback antes de cualquier parche real (hallazgo 2).
5. Condicionar flags MSVC en CMake.

## Pruebas pendientes

Compilación local x86; CI de la rama de integración; prueba real con Ultimate ASI Loader y un `gta_sa.exe` 1.0 US genuino (el contrato solo está verificado en fuente); medición de coste de arranque; prueba de coexistencia con SilentPatch.
