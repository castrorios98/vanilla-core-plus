# CODEX-CORE-001 · Consolidación del núcleo

**Estado al 8 de diciembre de 2026:** validación de host Win32 x86 completada. Instalación y ejecución en GTA bloqueadas por el protocolo pre-GTA. Fuente funcional `7e269b345f5c8224646556cddf9ebae5275b6b8a`, árbol `b6dbaf4ea908823800023f4cf73af4e217bd0797`.

## Base y entregas reconciliadas

El inventario inicial de `origin` incluyó 52 ramas y cero tags. Se actualizaron las cinco referencias de PR anunciadas (tres cabezas y dos referencias de merge de prueba). La base `26504f1` de `codex/core-030` preserva CORE-029, COMPAT-012 y el diagnóstico pasivo del ejecutable, e integra límites, timecycle, streaming y sus regresiones.

| Entrega | Disposición |
| --- | --- |
| OpenCode LIMIT-001/002 (`424a6f8`, `285d731`) y ChatGPT LIMIT-003 (`62e999f`) | Equivalencias comprobadas con `git cherry` y `git log --left-right --cherry-mark`. CORE-030 los preserva como `c68851c`, `ac9284d` y `0231a78`, con el ciclo de cuarentena en `6c6b3ab`. |
| Claude CORE-015 (`d55fc6b`) y LIMIT-003/004/005 (#36–38) | El contenido de `prototypes/cooperative` coincide y las pruebas del modelo están integradas. Se contrastaron los hallazgos sobre `execute`, la reserva previa, la publicación incierta, la vida del lease y el apagado lógico. |
| FreeBuff CORE-026–029 y Codex COMPAT-012 | Ancestros de CORE-030. Se conserva su cobertura de identidad, ABI, temporización, render y propiedad de rangos. |
| Vibe FIX-002 (`c78d07c`) y Codex STREAM-002 (`40ed002`) | FIX-002 tiene parche equivalente (`ad2bb1d`). El capturador PDH y el smoke ya están integrados mediante `d770cdc`. |
| Kilo LOD-003 (`dd39a25`) | Queda pendiente reconciliar tipos API, índices de 16 bits y regresiones del selector actual. Su commit elimina 425 líneas de la suite RENDER-001. Se conserva el selector probado de CORE-030. |
| `main` y PR #9, #17, #18 | `main` aporta una revisión documental de DeepSeek. Se contrastaron las pruebas de ciclos de carga/descarga, guardas del buffer de huella y exportaciones PE del host. La base ya contiene esos controles y mantiene la política pre-GTA. |

## Correcciones y alcance de seguridad

| Hallazgo | Corrección verificada | Condición para activar en el motor |
| --- | --- | --- |
| Un handle nuevo podía volver a publicar un pool o reclamar un rango ya publicado. | El identificador y journal permanecen en la tabla de proceso incluso después de destruir el handle. Los duplicados y solapes se rechazan antes de adquirir el lease. La reserva de 16 entradas precede a cualquier callback y cubre publicaciones y cuarentenas. El apagado lógico deniega descarga mientras existan recursos publicados o inciertos. | Proveedor con vida de proceso, exclusión de lectores y escritores, propiedad y retirada comprobadas. |
| `acquire_reader_exclusion` podía declarar éxito con token cero. `execute` devolvía handles de storage liberados o inciertos. | Token cero entra en cuarentena antes de reservar storage o escribir. El handle de resultado se expone como referencia prestada exclusivamente tras publicación y liberación confirmadas. La limpieza confirmada sigue el orden restaurar, desregistrar, liberar storage y soltar lease. | Prueba del proveedor real y de la validez de referencias del motor. |
| El rollback escribía incluso sobre bytes ajenos o ya originales. | Lee antes de restaurar, omite el rango intacto, restaura un parcial compuesto por bytes originales o propios y verifica la lectura posterior. Bytes incompatibles o restauración incierta retienen journal, lease y recursos. Los callbacks ambiguos de registro, publicación y liberación conservan la cuarentena terminal. | El proveedor debe garantizar exclusión durante la transacción. La coincidencia de bytes por sí sola carece de prueba de procedencia. |
| PtrNodeDouble podía aceptar planes por encima del presupuesto, del índice configurado o de la representación x86. | El plan divide el presupuesto efectivo por el tamaño del elemento antes de comparar la capacidad. Pruebas en presupuesto exacto y un byte por debajo, frontera de índice y frontera de tamaño x86. El límite x86 es aritmético. | Inventario completo de consumidores y metadatos del pool, asignación, inicialización, relocalización, retirada, concurrencia, presupuesto de memoria conjunto y coexistencia con OLA. |
| El binding admitía perfiles coincidentes con huella vacía y consultaba los bytes esperados después de ceder control al proveedor. | Exige i386, tamaño PE distinto de cero, digest no vacío y coincidencia exacta con el perfil. Copia los bytes esperados antes de llamar al lector. Conflictos, escrituras parciales, fallos de restauración y modificaciones ajenas se comprueban sobre memoria sintética. | Asociación verificable entre fingerprint, sitio y módulo cargado, límites de sección, bytes originales, exclusión de ejecución, protección de páginas y coherencia de caché. |

El punto de entrada `InitializeASI` solo inspecciona el ejecutable y publica diagnóstico pasivo. Los perfiles de GTA y las direcciones de parche requieren evidencia en el ejecutable exacto. `PatchRegistry` arbitra participantes del mismo registro. La tabla de expansión arbitra sus propias transacciones. La coordinación entre ambos y con escritores externos exige un contrato común antes de conectar los adaptadores. `CapacityLimit` sigue siendo un modelo contable y su callback booleano carece de un contrato de propiedad apto para memoria del motor.

La matriz de convivencia está pendiente en el loader real. Para **SilentPatch** hay que resolver propietarios de las correcciones de temporización y timecycle. Para **Open Limit Adjuster** hay que evitar propiedad concurrente de pools, límites y referencias. **MixSets y Proper Streaming** requieren un presupuesto compartido y confirmación de descarga. **Framerate Vigilante, Project2DFX y SkyGfx** requieren comprobar relojes, estado de render y puntos de intervención en la combinación exacta. COMPAT-012 conserva además las condiciones de productor y reinicio cooperativos para consumidores del núcleo. Las pruebas sintéticas validan las reglas de conflicto y reversión en host.

## Rendimiento y verificación local

- Los cambios de límites y binding se ejecutan en admisión, expansión o restauración. Las entradas de proceso retienen hasta 64 KiB de bytes originales y otros 64 KiB de reemplazo cada una. El máximo persistente de payload es 2 MiB más metadatos, aparte del storage del proveedor. Presupuesto integrado de pools y VRAM, mediciones de frametime y costo real del pacing siguen pendientes.
- El scheduler conserva arreglos de 256 entradas para cola y residencia. La selección por solicitud y por expulsión hace un barrido acotado. El consumidor real debe limitar las expulsiones por frame y confirmar la descarga. El pacer conserva cálculo sin asignaciones en la ruta de planificación.
- MSVC 19.44 y SDK 10.0.26100 con CMake `Visual Studio 17 2022`, `-A Win32`, `VCP_BUILD_ASI=ON`, `BUILD_TESTING=ON`. **Debug 55/55 y Release 55/55**. NATIVE-001 ejecutó 100 comprobaciones por configuración. Incluye carga e inicialización repetida del ASI en host sintético con inspección nominal y fallida, conflictos, fallo parcial, agotamiento de cuarentena y apagado concurrente.
- AddressSanitizer MSVC x86 `RelWithDebInfo`, `VCP_BUILD_ASI=OFF`, `/fsanitize=address`, `/INCREMENTAL:NO` y `ASAN_OPTIONS=quarantine_size_mb=1:halt_on_error=1`. **19/19** pruebas dirigidas de pool y binding. El probe inicial con CRT Debug falló por `VCASAND.lib`. Se configuró el probe en `RelWithDebInfo`, con el runtime i386 junto a los ejecutables de prueba.
- Smoke PDH en Windows PowerShell 5.1, `tests/stream_capture_smoke.ps1`, con política `RemoteSigned` de proceso. **8/8 muestras**, dos marcas y casos de PID incompatible, marca tardía y salida o reemplazo del proceso. El capturador mide contadores de host. La evaluación A/B del juego requiere una sesión autorizada.
- `vanilla-runner` no se resolvió en `PATH`. Windows identifica `C:\VanillaRunner` como directorio y denegó enumerar su contenido incluso tras concederse lectura a la sesión. La versión, operación y alcance del runner quedaron sin verificar. El alcance ejecutado fue exclusivamente host aislado y procesos sintéticos.

| Artefacto local de host | Formato | SHA-256 |
| --- | --- | --- |
| `Debug/VanillaCorePlus.asi` | PE32 i386, CRT Debug, 6 exportaciones | `A31DB98E8D01DA9336FA80F942A5DF831C51420E486636DE2C64DEBABCE34426` |
| `Release/VanillaCorePlus.asi` | PE32 i386, 6 exportaciones | `CFDEB83245245E1F377DEAC44354E63F4A04F2E6C56C2007C652A24556DF2967` |

## Disposición del candidato

**Bloqueado para instalación.** Se acreditó el host sintético. Quedan pendientes la evidencia nativa del ejecutable y el loader, la coexistencia con mods, la auditoría independiente del árbol exacto, la autorización del propietario y la primera prueba pasiva en copia respaldada. Los módulos sin acreditar permanecen desactivados. Los hashes identifican los dos binarios locales de diagnóstico. El ZIP instalable queda condicionado a esas puertas.
