# FREEBUFF-CORE-041 — Interoperabilidad cooperativa y ciclo de vida de proveedores

**Fecha:** 2026-12-09 · **Rama:** `freebuff/core-041` · **Issue:** [#43](https://github.com/castrorios98/vanilla-core-plus/issues/43)
**Estado:** candidato host. Sin GTA, sin hooks, sin ASI, sin instalación, sin merge, sin CI pago, sin cambios en otros mods.

## 1. Base y verificación de ramas

| Referencia | SHA | Fecha | Nota |
| --- | --- | --- | --- |
| `origin/main` | `2452983`… | — | Solo AGENTS, README y dos documentos; sin código |
| `origin/freebuff/field-interop-040` | `cdf4a89b4dddc86323e2bdf00f90e946ff2706b7` | 2026-12-08 23:21 | **Base elegida**: punta más reciente |
| `origin/codex/core-consolidation-001` | `c4dc0b6` | 2026-12-08 11:38 | Anterior; su contenido está en la base |
| `origin/kilo/adh-003` / `adh-002` | `0caaa22` / `f2433b0` | 2026-12-08 16:40 / 16:38 | Posteriores en fecha, pero de otro alcance (adherencia), sin tocar el gateway |
| `origin/freebuff/core-029` | `b50eab6` | 2026-12-05 | Ancestro directo de la base |

**Dos hallazgos de verificación.**

1. La copia local del proyecto tenía una **modificación sin commitear** en `tests/compat_abi/gateway.cpp` que volvía a exigir proveedor único en `subscribe` y `publish`. No pertenece al commit `cdf4a89` ni a la rama: la descarté con `git checkout --`. La base real permite suscripción y publicación por generación concreta, como dice el mensaje de `f58a99e`.
2. El documento `docs/FIELD-INTEROP-040.md` afirma que `subscribe` y `publish` "still require exactly one active provider". **Eso ya no es cierto en el código de la misma base.** El documento quedó desfasado respecto a `f58a99e`. Lo registro como inconsistencia; no lo edito porque es documentación de otra entrega.

**Reconciliación con #42.** #42 reporta Windows x86 Release **36/36**. En esta máquina, con el mismo Visual Studio 2022 BuildTools, la base limpia ejecuta **36 pruebas y 2 fallan**:

- `vcp_hook_ownership_host`, línea 141: `adapter_.finishFrame() && samples_ == samples && ticks_ == coreTicks`.
- `vcp_traffic_passive_host`, línea 100: espera `VCP_ABI_AMBIGUOUS` de `client.attach(query)`.

Ambos fallan **antes y después** de mis cambios, así que son previos y ajenos a CORE-041. El "cero errores" de #42 no se reproduce aquí; queda como pendiente de revisión, sin atribuirlo a una causa que no comprobé.

## 2. Selección por proyecto frente a coexistencia real

Hay que separar dos cosas que #42 mezcla:

- **Selección por proyecto (acreditada en host).** `discoverProject(project, …)` devuelve el proveedor de ese proyecto si hay exactamente uno; `AMBIGUOUS` si hay más de uno; `UNSUPPORTED` si el proyecto no está montado; `ABSENT` si no hay ningún proveedor.
- **Coexistencia real de publicación (no acreditada).** Con tres proveedores montados, cada uno publica en sus propios suscriptores y avanza su propio `TickBroker`. **No hay flujo de tick fusionado, ni orden entre proveedores, ni deduplicación cruzada.** Un consumidor de Owner no recibe los ticks de Physics. Eso es coexistencia de registro y de publicación independiente, no interoperabilidad nativa.

Los tres modos reales (Physics, Gas Station, Car Owner) **no adoptan** este contrato todavía: no hay binario de ninguno que llame a `VanillaPlus_QueryAbi` en este repositorio. La adopción es trabajo de cada mod.

## 3. Cambios implementados

### 3.1 `tests/compat_abi/gateway.cpp` / `.hpp`

1. **Registro duplicado por proyecto.** `mount` rechaza un segundo proveedor para un proyecto ya montado con `VCP_ABI_DUPLICATE` y **no toca** al existente. Antes el segundo entraba y solo la búsqueda fallaba con ambigüedad; ahora el conflicto se informa en el registro, que es donde se puede rechazar.
2. **Descarga lógica deja el ciclo de vida limpio.** `retire` con éxito borra las filas de suscripción de esa generación (defensivo y acotado: nunca supera el array fijo) y lo cuenta en `droppedSubscriptions()`. Añadí `activeSubscriptions()` para comprobar la invariante de que no quedan filas vivas.
3. Sin cambios en el tamaño, orden ni offsets de `compat_abi.h`. `VcpAbiTableV1` sigue en 28 bytes y `VcpAbiTableV1_1` en 32. Las pruebas de layout siguen pasando.

### 3.2 `include/vcp/coop_handoff.hpp` (nuevo, portable)

Modelo de política del traspaso cooperativo Physics / Gas / Owner. **No es un hook, no es ABI y no es una acreditación.** No lee estado del juego y **todas las capacidades están apagadas por defecto** (`kDisabledCapabilities`, con `static_assert`).

- `Consent::{Unknown, Allowed, Denied}`: un dato ausente **nunca** se convierte en permiso.
- Orden de decisión: conflicto → proveedor ausente → misión protegida → combustible desconocido → combustible cero → permitido.
- Combustible cero y protección de misión son **reglas pedidas en #40**, no semántica inventada; los datos llegan como hechos del llamante y no se derivan de nada.
- No hay contrato acreditado de nivel de combustible ni de estado de misión en este repositorio. Por eso el header **no se usa** en ninguna ruta activa y las capacidades quedan documentadas como bloqueadas.

## 4. Pruebas

`tests/compat_abi/field_interop_041_test.cpp`: **74 aserciones**, ejecutadas en 6 permutaciones de orden de carga.

| Caso | Qué comprueba |
| --- | --- |
| Órdenes de carga | Las 6 permutaciones de Physics/Gas/Owner dan la misma respuesta por proyecto y `AMBIGUOUS` global |
| Ausencia | Sin proveedores, `discoverProject` = `ABSENT`; proyecto no montado = `UNSUPPORTED` |
| Registro duplicado | Segundo proveedor del mismo proyecto = `DUPLICATE`; el primero conserva su generación |
| Revocación | Tras `retire`, el proyecto deja de ser visible y la generación anterior da `STALE` |
| Descarga lógica | Con consumidor vivo, `retire` = `BUSY`; tras `unsubscribe`, `retire` = `OK` y no quedan filas |
| Callbacks tardíos | Tras retirar, publicar la generación vieja da `STALE` y el contador de callbacks no cambia |
| Versiones incompatibles | `QueryAbi(2,0)` y `QueryAbi(1,2)` = `VERSION` y no escriben la salida |
| Recibos antes del primer tick | El primer recibo `{1,1}` se entrega una vez; el duplicado se rechaza y no se reentrega |
| Duplicados de tick | Repetir `{1,1}` o `{1,2}` = `REJECTED`; época ajena = `INVALID`; nunca se reproduce |
| Suscripción duplicada | Mismo consumidor y sitio = `DUPLICATE` |
| Publicación independiente | Owner y Physics publican en sus propios suscriptores; un sitio no declarado = `UNSUPPORTED` |
| Recursos acotados | Cuatro proveedores montados; el quinto = `CAPACITY` |
| Combustible cero | `FuelZero` deniega y `allows_action()` es falso |
| Protección de misión | Gana sobre depósito lleno; `Mission` deniega |
| Datos desconocidos | Combustible desconocido = `Unknown`, nunca `Allowed` |

**Contraste con OWNER-032.** El recibo se acepta antes del primer tick, se entrega una sola vez y el duplicado se rechaza sin reentrega. La deduplicación la hace el `TickBroker` existente; no añadí un segundo libro de recibos para no duplicar esa lógica.

`tests/compat_abi/interop_bench.cpp` (nuevo) mide el camino de publicación con carga igual.

## 5. Resultados reales

Windows x86 (Win32), Visual Studio 2022 BuildTools 17, CMake 4.4.4, generador `Visual Studio 17 2022`, `-A Win32`, `BUILD_TESTING=ON`.

| Configuración | Resultado |
| --- | --- |
| Release | **37 pruebas: 35 pasan, 2 fallan** (las dos previas descritas en §1) |
| Debug | **37 pruebas: 35 pasan, 2 fallan** (las mismas dos) |
| `vcp_abi_interop_tests` | **Pasa en Release y Debug** |

**Sanitizers.** ASan de MSVC no soporta Win32 x86, así que no hay ASan x86 en esta máquina. Lo disponible se ejecutó sobre el header portable nuevo en WSL g++ 13.3 con `-fsanitize=address,undefined`: **7/7 comprobaciones, sin informes**, y también en `-O2`. El gateway completo no se puede compilar en WSL porque `compat_abi.h` exige Win32 x86 por `#error`. Queda como límite, no como prueba hecha.

### A/B con carga equivalente

`vcp_abi_interop_bench --iterations 4000 --providers 1|3`, Release x86, tres repeticiones por variante. Ambas variantes: 4 suscriptores sobre el mismo proveedor medido y **16 000 callbacks** entregados.

| Métrica | 1 proveedor montado | 3 proveedores montados |
| --- | --- | --- |
| `avg_us` (3 corridas) | 0.0757 / 0.0848 / 0.0772 | 0.0771 / 0.0775 / 0.0818 |
| mediana de `avg_us` | 0.0772 | 0.0775 |
| `p50` / `p95` / `p99` | 0.1 / 0.1 / 0.1 | 0.1 / 0.1 / 0.1 |
| `max` | 0.3–0.4 | 0.4 / 0.4 / 14.8 |

Lectura honesta: la diferencia de medianas (0.3 ns) es **menor que la resolución del reloj** (~100 ns: `p50` cae siempre en 0.1 µs). **No se afirma mejora ni regresión**; lo que sí se ve es que montar tres proveedores no añade trabajo al camino de publicación del proveedor medido, porque cada uno tiene su propio broker. El `max` de 14.8 µs es un atípico de planificación, no coste del camino. Nada de esto es frame time ni FPS.

## 6. Archivos y SHA-256

| Archivo | SHA-256 |
| --- | --- |
| `include/vcp/coop_handoff.hpp` (nuevo) | `0196fe7ccc6c947ede61a038cfb7c2b6d88a79ef1c7088441a20c529a1bacd12` |
| `tests/compat_abi/field_interop_041_test.cpp` (nuevo) | `c32d509dc8fd3998facf95a689d4bf00f078ceca8fa4c0c3c6af23213a9e59af` |
| `tests/compat_abi/interop_bench.cpp` (nuevo) | `4b1add807078c0097828f1bb5494e550ac209af2a51b4c95b3afe90cc6e56a28` |
| `tests/compat_abi/gateway.cpp` | `8113d8effe6189d51d5c647f6b69c9c11607979ea8c79337bf205ba6f6b4191e` |
| `tests/compat_abi/gateway.hpp` | `c8fdd0c9f1211ef7d54c35c54c3ca915265d2048778dc8d4ea370cb82739ea02` |
| `CMakeLists.txt` | `88fe557404614d94740eb07f55d2c357baf5ac521e502b0ae2483883113b7cbc` |

## 7. Bloqueos y límites

1. **Sin contrato acreditado de combustible ni de misión.** El modelo existe, pero ninguna capacidad está activa y no se conecta a Gas Station ni a Car Owner. Los datos de campo de #40 (10 daños, 4 apagados al salir, 0 encendidos) no acreditan por sí solos ni un fallo de arranque ni una causa.
2. **Sin binarios reales.** No hay logs originales del 8 de diciembre, ni matriz de orden de carga real, ni binarios de los tres mods. Todo es host sintético.
3. **Sin adopción nativa.** Physics, Gas y Owner no llaman a esta API en este repositorio; la adopción y el adaptador nativo siguen pendientes.
4. **Sin ASan x86.** No disponible con MSVC; sólo el header portable se probó con ASan/UBSan.
5. **Dos fallos previos** en `vcp_hook_ownership_host` y `vcp_traffic_passive_host` siguen abiertos y sin diagnosticar. No los toqué para no cambiar pruebas ajenas.
6. **Sin hooks, GTA, instalación ni merge.** `main` sin cambios.

## 8. Pendientes

- Diagnosticar los dos fallos previos (¿dependen de DLLs ausentes en el entorno, de una expectativa desfasada de #42, o de un defecto real?).
- Corregir `docs/FIELD-INTEROP-040.md`, que describe un comportamiento de proveedor único que el código ya no tiene.
- Orden de carga y revocación con los tres binarios reales y sus logs originales.
- Contrato acreditado de combustible y de estado de misión antes de activar `coop_handoff`.
- Adaptador nativo y revisión independiente antes de cualquier ASI, según `PROTOCOLO_VALIDACION_PRE_GTA.md`.

## 9. Estado

El candidato host está implementado y probado en Windows x86 Release y Debug, con 74 aserciones nuevas, un defecto de registro corregido y un límite de ciclo de vida cerrado. Las capacidades cooperativas siguen **desactivadas** porque falta el contrato acreditado. No se declara interoperabilidad nativa, ni mejora de rendimiento, ni mod terminado.
