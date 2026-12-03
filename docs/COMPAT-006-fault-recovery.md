# COMPAT-006 · Fallos y recuperación del coordinador

## Checkpoint 0. Alcance y base

Base exacta COMPAT-005 `1f773d0b944c816e58dcc819374581ac862cd617`. Rama aislada `codex/compat-006-fault-recovery` verificada. Se leyeron AGENTS, WORKFLOW, TASKS, PROJECTS y el protocolo pre-GTA. COMPAT-005 informó 14/14 por configuración. Este checkpoint no incluye ejecuciones nuevas. Alcance exclusivo de pruebas del gateway, coordinador y consumidores de host, con ASI desactivado. Sin cambios funcionales, hooks, GTA ni merge. El Hub muestra turno liberado y CLI en pausa. Se reservará el turno propio antes de compilar.
