# COMPAT-001 · Coordinador experimental de suscripciones

## Checkpoint 0 · Base y alcance

[Hub #2](https://github.com/castrorios98/vanilla-plus-hub/issues/2) y POLICE-007. Revisados WORKFLOW, AGENTS, TASKS y protocolo pre-GTA. La rama aislada `codex/compat-001-coordinator` comienza en `99bc376ec7ab151c21a8b80abed0af9a23f1a303`. Se contrastaron `chatgpt/interop-tick-prototype` (548d5af), `chatgpt/interop-core-003` (19530ec), la validación Win32 de la base y el estado pre-GTA del Hub. Ya existen TickBroker, ABI v2 sintética, alta/baja cooperativas, generación y pruebas de bytes simulados. El código previo no coordina overlay/reinicio ni garantiza orden al invertir la carga. El registro nativo no es un proveedor exportado.

Se reutilizará TickBroker con orden explícito opcional y cuatro sitios lógicos: tick, overlay mapa, overlay minimapa y restart. La nueva ABI y la validación de propietario/bytes se limitan a un objetivo de pruebas y buffers del host. Sin integración de juego o de ASI de producción. No hay pruebas nuevas en este checkpoint. Siguiente: implementar núcleo y pruebas de orden, ciclo de vida y rechazo seguro.

## Checkpoint 1 · Núcleo sintético y contrato

Se reutiliza TickBroker por sitio, con alta, baja y aceptación de secuencia existentes. El broker conserva orden de registro por defecto; COMPAT-001 selecciona orden por ID propietario, solo dentro del sitio. El coordinador mantiene una reserva de propietario única y atómica de los cuatro sitios simulados, revalida las matrices de bytes antes de entregar eventos y bloquea entregas/altas ante divergencia. Permite retirar callbacks y liberar sólo su contabilidad sin escribir bytes. El registro serial no reutiliza tokens de otros sitios ni de generaciones previas. Restart abre nueva época; tick y ambos overlays deben pertenecer a la época vigente. Obliga al hilo del host y rechaza reentrada cruzada. ABI C v3 opcional, con versión, tamaño, capacidades y generación; clasifica proveedor ausente, ambiguo e incompatible.

MSVC x86 Release, `VCP_BUILD_ASI=OFF`, un job: CTest dirigido 2/2 (`vcp_compat_tests` y `vcp_tick_tests`), salida 0. Se verificaron orden, epoch/duplicados, rival, bytes extraños antes y durante el uso, baja segura, token y conflicto de hilo/reentrada. El objetivo nuevo se compila sólo con BUILD_TESTING. Siguiente: ejercitar dos DLL reales en ambos órdenes con fallback de paso por el host.

## Checkpoint 2 · Dos DLL Win32 y fallback

El ejecutable aislado carga dos DLL con exports de alta y baja mediante rutas explícitas. En A→B y B→A, los cuatro sitios entregaron callbacks por ID de dueño, independiente de orden de carga. El host simuló una llamada original exactamente una vez y no avisó a consumidores al faltar el proveedor, presentar ABI incompatible o ambigua, o detectar generación ajena. Probó rechazo de registros duplicados, tamaño/capacidad incompleta de ABI, altas/bajas desde otro hilo y recuperación, reinicio y rechazo de época antigua, retirada anterior a FreeLibrary, desaparición del mapeo, recarga, y ausencia de callback a la DLL retirada. Bytes extraños tras registro bloquearon entrega y nuevas altas, conservaron los bytes y permitieron desmontaje ordenado. La prueba portable también verifica orden de registro histórico y que la divergencia ya observada permanece bloqueada hasta recrear el proveedor.

Compilación Win32 Release serial, sin ASI, y CTest dirigido `vcp_compat_tests` + `vcp_compat_host`: **2/2**, salida 0. La traza confirma las dos permutaciones. Siguiente: matriz completa Release/Debug, hashes/PE y verificación de que el prototipo no se incorpora a un ASI.

## Checkpoint 3 · Revalidación Win32 y entrega

Código probado: `a80d2e7f618bffbaf944f36c5c3864fd0c077690`. CMake/CTest 3.31.6-msvc6, generador Visual Studio 17 2022, MSVC 19.44.35230 x86. Configuración `cmake -S . -B <build> -A Win32 -DBUILD_TESTING=ON -DVCP_BUILD_ASI=OFF`; compilación Release y Debug con `cmake --build <build> --config <config> --parallel 1 -- /nodeReuse:false`; `ctest --test-dir <build> -C <config> --no-tests=error --verbose --output-on-failure`. Los CHECK no dependen de NDEBUG.

| Suite | Release | Debug |
|---|---:|---:|
| `vcp_core_tests`, `vcp_tick_tests`, `vcp_interop_host`, `vcp_compat_tests`, `vcp_compat_host`, `vcp_boot_tests`, `vcp_patch_model_tests`, `vcp_parser_mutation_tests` | 8/8 | 8/8 |
| Host COMPAT-001, `--repeat until-fail:5` (dos permutaciones por ejecución) | 5/5 | 5/5 |

Todas las invocaciones anteriores salieron con código 0. Dumpbin confirmó PE32 i386 en el host y las dos DLL de cada configuración, y exactamente `CompatAttach` y `CompatDetach` en las DLL de prueba. No se produjo un archivo ASI. No se ejecutó Linux, CI ni la suite de carga del ASI, deliberadamente fuera de este build sin ASI.

| Artefacto aislado | SHA-256 Release | SHA-256 Debug |
|---|---|---|
| vcp_compat_host.exe | `08a1e9b865772748782f08a3f99aba3aedf6cc63ed4038b77dcf1966c07e1b5f` | `e5b58e511589f780b197012e92680770e8652dee0bb11045a31604f474e22aab` |
| vcp_compat_client_a.dll | `17d76f40b7f899ad805914ed65060f99d31a0cd4dd12d87b9e5a74cd1a9020f8` | `30a2c9bed8bd0bf6c063aea3c5e9d63f914feec29d0298542fb4d80fad5c8386` |
| vcp_compat_client_b.dll | `c7ca3db775cd14f57f927324bcd4906885f02d63f4cff7c183a4a6febee97e6d` | `dc455658fd72428e7fd22d9fa26dc1b6e191b2b3ab364c7aa7a847a54efae336` |

### Contrato para revisión de la integración futura

- Referencias del issue: tick `0x53E981`, overlay mapa/mini `0x5759E4` y `0x5869BF`, restart `0x53C6DB`. Se modelaron como cuatro sitios lógicos. El fixture no contiene esas direcciones ni conoce instrucciones del juego. Una única reserva local cubre los cuatro snapshots; divergencia de cualquiera bloquea el proveedor, permite detach y nunca repara bytes ajenos. Tras reinicio, las notificaciones viejas se rechazan por época.
- Un host de confianza anuncia una tabla por versión, tamaño, capacidades y generación. Identificador de cliente único y orden estable ascendente sólo dentro de cada sitio; las dos capas de overlay no se confunden. En la ABI del fixture se incluye el callback de traza únicamente para las pruebas. No hay una política definitiva de prioridades de render, export de producción ni descubrimiento global. No es una frontera contra DLL maliciosas o punteros inválidos.
- La llamada original simulada es un contador del host y ocurre una sola vez antes de notificar. Con proveedor ausente, ambiguo, incompatible, caducado o bloqueado por bytes, el host conserva ese paso sin notificar. Un adaptador futuro debe conservar la semántica, orden, ABI y retorno nativos de cada sitio tras verificarlos por build. No se prueba una llamada a GTA.
- Alta, publicación y baja pertenecen al hilo propietario; se rechaza también la reentrada. La descarga practicada es cooperativa: baja de todos los callbacks antes de FreeLibrary, comprobación de que se desmapea la DLL y verificación de que la otra continúa. Una descarga forzada o fallo de proceso no se modelaron como recuperables. No implementar fallback nativo directo si faltan proveedor o evidencia de propiedad.
- Pendiente antes de integrar: validar fingerprint, ventanas reales de bytes y dueño por versión; elegir un solo adaptador por sitio y migrar consumidores sin doble registro; auditar rollback, orden completo nativo, identidad/lifetime y presupuesto. Probar artefactos reales y órdenes de carga, pares de mods y la matriz combinada en una copia autorizada, conforme al protocolo. RenderWare, pad, motor/pedal, garaje y autopiloto siguen fuera de este hilo de trabajo.

Turno liberado. El resultado es compatibilidad demostrada **entre dos DLL de prueba en el host**, con el contrato en revisión. No certifica coexistencia de los ASI actuales en GTA. Sin hooks, acceso al juego, cambios en ASI instalados ni merges. **Pre-GTA no aprobado.**
