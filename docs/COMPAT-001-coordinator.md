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
