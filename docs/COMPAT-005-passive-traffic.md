# COMPAT-005 · Contrato y adaptador pasivo de Traffic AI

## Checkpoint 0. Revisión y reserva

Base Core `b861ddf404294c85d351f1924813452fadfb9d33`, rama `codex/compat-005-passive-traffic`. Se leyeron el protocolo pre-GTA, las instrucciones y el flujo del Hub, el informe COMPAT-004 y la corrección COMPAT-005. COMPAT-004 informó 5/5 dirigidas en Win32 Release, evidencia de GitHub Copilot CLI. Este checkpoint no incluye ejecuciones propias. El catálogo vigente de PROJECTS tiene seis entradas principales y menciona Car Owner aparte. El catálogo de COMPAT-004 omite Police AI. Se verificarán los nueve repositorios y sus identificadores antes de fijarlos. Se preservará el prefijo ABI 1.0 y se resolverán identidad, callbacks y agotamiento de contadores en una revisión menor. Traffic AI tiene ramas concurrentes para lectores offline y validación diagnóstica. El adaptador se desarrollará en el host experimental de Core y quedará fuera de los targets productivos. Sin D4, hooks, ASI de producción, GTA ni merge.

## Checkpoint 1. Catálogo y revisión de Traffic AI

El [catálogo del Hub](https://github.com/castrorios98/vanilla-plus-hub/blob/d2c529789f2b9f01ec9a437ab7d9e617adee4d7a/PROJECTS.md) fija nueve IDs únicos del 1 al 9. GitHub confirmó nueve repositorios distintos. Police AI vuelve al catálogo y Car Owner conserva su alcance de interoperabilidad. Los IDs locales de los fixtures anteriores permanecen en sus respectivos fixtures (v3 experimental de COMPAT-001/002 y C 1.0 de COMPAT-003). No equivalen a los IDs ABI 1.1 ni definen prioridad de dibujo nativo.

Rama de código Traffic `revision/nucleo-numerico` en `a97160a6a73595e4d0c4ab8f8ffdea25aaf2cc8b`. Se leyó `src/diagnostic/passive.cpp` (blob `311de77da36be72d8158744fa4a47e026fdbf33c`). El diagnóstico ya conecta `sample` a `gameProcessEvent` mediante Plugin-SDK y su salida D3 usa formato 2 por ventanas. Las ramas `chatgpt/traffic-019-log-reader` (`05735b18`) y `chatgpt/traffic-020-semantic-reader` (`f16edb8a`) sólo cambian lector offline, pruebas y documentación con respecto al baseline. `copilot/traffic-018-win32-validation` (`61ffbcbc`) sólo agrega documentación. El adaptador aislado no llamará al sampler ni al escritor. OWNER-TRAFFIC-018, D1/D2/D3 y sus ramas siguen independientes. D4 queda fuera de alcance.

Inspección estática. Git sin credenciales directas no abrió Traffic o Hub, pero el conector verificó sus contenidos y referencias. No se encontró compilador Win32 alternativo en PATH, ubicaciones LLVM habituales ni MinGW32 estándar.

## Checkpoint 2. Comunicación ABI 1.1

- La misma exportación Win32 x86 `VanillaPlus_QueryAbi` y el mismo `__cdecl` entregan 28 bytes para un consumidor 1.0. La petición explícita 1.1 exige 32 bytes y añade `discover_project` en el offset 28. Tamaño pequeño, versión no soportada y errores de descubrimiento dejan la salida intacta. La capacidad del buffer nunca implica autorización para escribir una extensión que el llamador no solicitó.
- El registro residente verifica ID de proyecto antes de negociar la máscara requerida. Sin proveedor devuelve `ABSENT`, con más de uno `AMBIGUOUS`, con un proyecto distinto o sin capacidad requerida `UNSUPPORTED`. Se ignoran opcionales desconocidos. Identidad, generación y capacidades son independientes. Los nombres y valores del catálogo están en el Hub y los valores numéricos se fijan también en la cabecera C.
- Callbacks síncronos en hilo propietario con evento prestado de solo lectura. Deben retornar sin bloquear, propagar excepciones ni reentrar, desprenderse o descargar su módulo. Tras cualquier fallo de retirada quedan vivos el código, userdata y tokens pendientes. La baja fuera del despacho precede a la descarga. Cambios de proveedor únicamente fuera del despacho.
- Cero y `UINT64_MAX` están reservados. Al llegar al límite se devuelve `CAPACITY` y no se asigna ni reutiliza ningún valor. Los tokens ya emitidos permiten baja cooperativa. Una generación anterior o un token previamente retirado devuelve `STALE`. El contador de frontera se acelera únicamente en el fixture.
- Tick, mapa, minimapa y reinicio son fases independientes. Estado que sobrevive a un tick requiere negociar también reinicio, salvo prueba separada de reset. Ante ausencia, ambigüedad, incompatibilidad o caducidad, un consumidor queda inactivo para esa ruta y nunca instala un hook como fallback. Cualquier modo autónomo futuro requiere comprobaciones independientes de propietario, build y bytes en su alcance autorizado. La prioridad de dibujo nativo queda fuera de la ABI.
- El gateway y los cambios de frontera están en fixtures separados. No se añade búsqueda, asignación, E/S ni ordenación al despacho existente. El contrato presupone participantes cooperativos.

Prueba dirigida MSVC x86 Win32 Release con ASI desactivado: **5/5 CTest**, salida 0. Incluye layout C/C++, conservación de 1.0 con DLL independientes, identidad correcta/incorrecta/ambigua, hilo incorrecto y aceptación del último token previo a agotamiento, con rechazo del siguiente y retirada posterior. El primer build se detuvo por la macro Win32 `max` en el test de frontera (`C4003` con `/WX`). Se sustituyó la expresión por `UINT64_MAX` y se repitió la compilación dirigida con éxito.

## Checkpoint 3. Primer adaptador pasivo de Traffic AI

DLL de pruebas del host aislado de Core. Consulta explícitamente ABI 1.1, exige proveedor Core (ID 1) y las fases tick y reinicio, y usa ID 2 para sus dos altas. El estado se vuelve activo después de confirmar ambas. Si la segunda falla se deshace la primera. Si la baja falla, el callback retenido queda inerte y se guardan el token y la función de retirada para reintentar. El reinicio limpia los contadores de la época anterior. El callback sólo registra época, última secuencia y contador saturado en memoria acotada. Usa la cabecera del mismo árbol, sin Plugin-SDK, búsqueda por módulo o llamadas al código D1/D2/D3. No se cambia el repositorio de Traffic AI.

MSVC Win32 Release dirigido: **1/1**, salida 0. El host probó proveedor ausente, versión antigua y tabla malformada, proveedor equivocado, ambiguo, falta de reinicio, duplicados, rollback y reintento, coexistencia con un consumidor de mapa, reinicio, conflicto de propiedad sintética y descarga efectiva de la DLL. El proceso aislado recorrió 24 ciclos después de calentamiento, con handles **71 → 71**. La medición corresponde al proceso de prueba. Falta la matriz completa de Release y Debug.

## Checkpoint 4. Matriz final

Código probado `bcf66337dc2d131bbce096f0821e6ce920eac5d6`, checkout limpio. MSVC 19.44.35230.0, CMake 3.31.6-msvc6, Windows SDK 10.0.26100.0, generador Visual Studio 2022 Win32, `BUILD_TESTING=ON`, `VCP_BUILD_ASI=OFF`. Se compilaron Release y Debug en serie con un job y se ejecutó CTest con descubrimiento previo de 14 pruebas por configuración. Build y CTest salieron con código 0. Release **14/14** (1,90 s) y Debug **14/14** (1,48 s). El adaptador completó 24 ciclos de carga y retirada en cada configuración, con 71 → 71 handles en ambas. El recuento es evidencia sintética local y no prueba coste de juego. Se conservaron las trece pruebas de COMPAT-003.

| Prueba | Release | Debug |
| --- | --- | --- |
| `vcp_core_tests` | Aprobada · 0.08 s | Aprobada · 0.05 s |
| `vcp_tick_tests` | Aprobada · 0.06 s | Aprobada · 0.05 s |
| `vcp_interop_host` | Aprobada · 0.60 s | Aprobada · 0.09 s |
| `vcp_compat_tests` | Aprobada · 0.02 s | Aprobada · 0.05 s |
| `vcp_compat_host` | Aprobada · 0.09 s | Aprobada · 0.09 s |
| `vcp_consumer_host` | Aprobada · 0.22 s | Aprobada · 0.24 s |
| `vcp_abi_layout_c` | Aprobada · 0.01 s | Aprobada · 0.44 s |
| `vcp_abi_layout_cpp` | Aprobada · 0.01 s | Aprobada · 0.04 s |
| `vcp_abi_gateway_tests` | Aprobada · 0.01 s | Aprobada · 0.05 s |
| `vcp_abi_host` | Aprobada · 0.02 s | Aprobada · 0.09 s |
| `vcp_traffic_passive_host` | Aprobada · 0.02 s | Aprobada · 0.08 s |
| `vcp_boot_tests` | Aprobada · 0.34 s | Aprobada · 0.07 s |
| `vcp_patch_model_tests` | Aprobada · 0.06 s | Aprobada · 0.04 s |
| `vcp_parser_mutation_tests` | Aprobada · 0.33 s | Aprobada · 0.07 s |

Se verificaron PE32/i386, SHA-256 y las exportaciones exactas `TrafficAttach`, `TrafficDetach` y `TrafficRead`. El cliente importa KERNEL32 y runtime de MSVC/CRT. El gateway se recibe por puntero, sin enlace estático o dinámico a Core, Plugin-SDK ni GTA. Cero ASI en el árbol de build.

| Configuración | Artefacto aislado | SHA-256 |
| --- | --- | --- |
| Release | `vcp_traffic_passive_host.exe` | `0720EE621574CDF0B36BB8E24092F1B4A044174C045D2B986F89CD42C61395E1` |
| Release | `vcp_traffic_passive_client.dll` | `8082180D4D6BCEF81761046DF2D6E6EA8945D2717EEEA5CDD5541644E8923E81` |
| Debug | `vcp_traffic_passive_host.exe` | `8C7BFA3556A2C270BA098FFD02F44463DB59251649953BC81421B99EB30ACB29` |
| Debug | `vcp_traffic_passive_client.dll` | `738840CA2B1D414FBCFDAC5C7D877AB897DAEA7CE22B5F0C2656DEAA99F2A736` |

El extractor inicial de los logs no contemplaba el espacio inicial de los índices CTest de un dígito. Se corrigió la lectura y se verificaron las 14 filas de cada configuración sin alterar resultados. Turno de compilación liberado. La validación con un segundo compilador, la revisión independiente de este SHA y cualquier integración productiva permanecen pendientes. El adaptador se entrega en el fixture de Core. No se montó el sampler de Traffic AI, no se ejecutó D4 ni se accedió a GTA.
