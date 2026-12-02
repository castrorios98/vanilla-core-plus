# CORE-CODEX-004 · Validación del ASI Loader

## Checkpoint 1 · Reserva, procedencia inicial y turno

2 de diciembre de 2026 (Costa Rica). Base de Core: `99bc376ec7ab151c21a8b80abed0af9a23f1a303`. Rama independiente: `codex/core-003-loader-validation`. Responsable: Codex Desktop. Seguimiento: [CORE-003 #8](https://github.com/castrorios98/vanilla-core-plus/issues/8).

Revisados WORKFLOW, AGENTS, PROJECTS y TASKS del Hub, las instrucciones en el candidato y en main y el [protocolo pre-GTA](https://github.com/castrorios98/vanilla-core-plus/blob/main/docs/PROTOCOLO_VALIDACION_PRE_GTA.md). La comparación de GitHub confirma que los dos commits posteriores en la rama de endurecimiento solo cambian su informe. Se volvió a calcular el SHA-256 local de los ASI Release y Debug y ambos coinciden con CORE-CODEX-003. Los binarios están disponibles para una prueba futura sin recompilar Core.

La cola actual asigna el siguiente turno pesado a GitHub Copilot CLI para TRAFFIC-CLI-018. No consta liberación. La ausencia de compiladores en el sondeo local no equivale a una liberación. El alcance actual es análisis y preparación sin compilar. Próximo paso: contrastar la publicación oficial Win32 de Ultimate ASI Loader v10.1.0, sus opciones y un modo reproducible para el host sintético. Ninguna ejecución del loader. Estado pre-GTA: **no aprobado**.

## Checkpoint 2 · Publicación oficial y contrato de alto nivel

La [publicación de ThirteenAG](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/tag/v10.1.0) identifica Ultimate ASI Loader v10.1.0 y lista `dinput8.dll` para Win32. `git ls-remote` con verificación TLS activa resolvió el tag a `3444a8a9be09f1d7da2a215e5619849007bac18c`. En los [activos publicados](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/expanded_assets/v10.1.0), el paquete Win32 `Ultimate-ASI-Loader-NoPDB.zip` declara SHA-256 `260cc5da8486c4857081bc311b87c582e811887d4da4090d2bf789cada7e54f5`. Se verificó la metadata; todavía no se compararon bytes descargados. La consulta directa a la REST API con curl de Windows falló por Schannel (`SEC_E_NO_CREDENTIALS`, código 35); la página oficial sí permitió verificar el digest.

El [código fijado de plugins](https://github.com/ThirteenAG/Ultimate-ASI-Loader/blob/3444a8a9be09f1d7da2a215e5619849007bac18c/source/loader/plugins/plugins.cpp#L43) carga cada ASI y resuelve `InitializeASI` después de que retorne LoadLibraryW, con deduplicación por módulo. Eso demuestra el orden nominal en fuente, no el contexto de todos los caminos de arranque. [El loader se fija al proceso](https://github.com/ThirteenAG/Ultimate-ASI-Loader/blob/3444a8a9be09f1d7da2a215e5619849007bac18c/source/loader/startup/startup.cpp#L661); la prueba debe usar procesos frescos y observar la salida, evitando una descarga en caliente forzada. Siguiente: identificar la licencia y la ruta de arranque soportada y preparar los controles del host. Aún sin compilación o ejecución del loader.
