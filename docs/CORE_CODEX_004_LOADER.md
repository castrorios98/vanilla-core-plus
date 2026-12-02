# CORE-CODEX-004 · Validación del ASI Loader

## Checkpoint 1 · Reserva, procedencia inicial y turno

2 de diciembre de 2026 (Costa Rica). Base de Core: `99bc376ec7ab151c21a8b80abed0af9a23f1a303`. Rama independiente: `codex/core-003-loader-validation`. Responsable: Codex Desktop. Seguimiento: [CORE-003 #8](https://github.com/castrorios98/vanilla-core-plus/issues/8).

Revisados WORKFLOW, AGENTS, PROJECTS y TASKS del Hub, las instrucciones en el candidato y en main y el [protocolo pre-GTA](https://github.com/castrorios98/vanilla-core-plus/blob/main/docs/PROTOCOLO_VALIDACION_PRE_GTA.md). La comparación de GitHub confirma que los dos commits posteriores en la rama de endurecimiento solo cambian su informe. Se volvió a calcular el SHA-256 local de los ASI Release y Debug y ambos coinciden con CORE-CODEX-003. Los binarios están disponibles para una prueba futura sin recompilar Core.

La cola actual asigna el siguiente turno pesado a GitHub Copilot CLI para TRAFFIC-CLI-018. No consta liberación. La ausencia de compiladores en el sondeo local no equivale a una liberación. El alcance actual es análisis y preparación sin compilar. Próximo paso: contrastar la publicación oficial Win32 de Ultimate ASI Loader v10.1.0, sus opciones y un modo reproducible para el host sintético. Ninguna ejecución del loader. Estado pre-GTA: **no aprobado**.
