# COMPAT-001 · Coordinador experimental de suscripciones

## Checkpoint 0 · Base y alcance

[Hub #2](https://github.com/castrorios98/vanilla-plus-hub/issues/2) y POLICE-007. Revisados WORKFLOW, AGENTS, TASKS y protocolo pre-GTA. La rama aislada `codex/compat-001-coordinator` comienza en `99bc376ec7ab151c21a8b80abed0af9a23f1a303`. Se contrastaron `chatgpt/interop-tick-prototype` (548d5af), `chatgpt/interop-core-003` (19530ec), la validación Win32 de la base y el estado pre-GTA del Hub. Ya existen TickBroker, ABI v2 sintética, alta/baja cooperativas, generación y pruebas de bytes simulados. El código previo no coordina overlay/reinicio ni garantiza orden al invertir la carga. El registro nativo no es un proveedor exportado.

Se reutilizará TickBroker con orden explícito opcional y cuatro sitios lógicos: tick, overlay mapa, overlay minimapa y restart. La nueva ABI y la validación de propietario/bytes se limitan a un objetivo de pruebas y buffers del host. Sin integración de juego o de ASI de producción. No hay pruebas nuevas en este checkpoint. Siguiente: implementar núcleo y pruebas de orden, ciclo de vida y rechazo seguro.
