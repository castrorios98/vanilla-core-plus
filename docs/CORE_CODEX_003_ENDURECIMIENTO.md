# CORE-CODEX-003 · Endurecimiento de CORE-003

## Checkpoint 0 · Reserva y alcance

2 de diciembre de 2026 (Costa Rica). Base exacta: `19530ec8215f404ae47975b2426207526abf5b78`. Rama: `codex/core-003-hardening`. Responsable: Codex Desktop. Seguimiento: [CORE-003 #8](https://github.com/castrorios98/vanilla-core-plus/issues/8).

Instrucciones del Hub, WORKFLOW, TASKS, PROJECTS y protocolo pre-GTA de Core revisados. Checkout aislado y SHA verificado. El trabajo se limita a CI/advertencias, fallos de lectura y bootstrap, pruebas de hilo y recuperación, pruebas de recursos y revalidación. API y comportamiento pasivo se preservan. No se detectaron procesos locales de compilación en la comprobación inicial. Se reserva un turno de compilación aislada, con un job local como máximo. No se ejecutaron pruebas en este checkpoint. Loader externo y auditoría independiente quedan para después. Estado pre-GTA: no aprobado.

## Checkpoint 1 · Release portable y advertencias

El job Linux portable fija `CMAKE_BUILD_TYPE=Release`. Los cuatro jobs pasan `--no-tests=error` a CTest y el workflow incluye la rama de endurecimiento. CMake usa la misma política de advertencias estrictas para los objetivos existentes, incluido el broker y los tres binarios del host interop. Las comprobaciones de pruebas siguen activas con NDEBUG. Se revisó el diff. MSVC Win32 Release compiló los objetivos afectados con `--parallel 1`, y `vcp_tick_tests` y `vcp_interop_host` pasaron (2/2, salida 0). El contraste Linux queda para la matriz del último cambio funcional. Siguiente: inyección de fallos de archivos y bootstrap aislados.
