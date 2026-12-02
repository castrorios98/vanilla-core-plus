# CORE-CODEX-002 · Validación independiente de CORE-003

## Checkpoint 1 · Alcance y SHA

2 de diciembre de 2026 (Costa Rica). Seguimiento de [CORE-003, issue #8](https://github.com/castrorios98/vanilla-core-plus/issues/8).

Se leyeron TASKS.md, PROJECTS.md y AGENTS.md del Hub, AGENTS.md de Core en el candidato y en main y el [protocolo pre-GTA vigente en main](https://github.com/castrorios98/vanilla-core-plus/blob/main/docs/PROTOCOLO_VALIDACION_PRE_GTA.md), que no está en el árbol del candidato. GitHub confirmó que `chatgpt/interop-core-003` apunta al SHA requerido `19530ec8215f404ae47975b2426207526abf5b78`. Se creó `codex/core-003-validation` desde ese SHA.

CMake registra ocho pruebas Win32 con ASI y BUILD_TESTING activos, y el candidato ya contiene el núcleo, bootstrap, broker, host sintético y modelo de parches en pruebas. Próximo paso: checkout aislado del SHA exacto y confirmación del alcance integrado. No se ejecutaron pruebas todavía. Estado pre-GTA: **no aprobado**.

## Checkpoint 2 · Checkout y alcance integrado

El checkout limpio `work/core-003-validation/source`, en rama local `codex/core-003-validation`, confirma el SHA exacto `19530ec8215f404ae47975b2426207526abf5b78`. Git HTTPS funcionó con OpenSSL y verificación de certificados activa, sin ajustes persistentes.

Desde CORE-002 `d09cfd67` hay 11 commits y 39 rutas cambiadas. Ya existen CORE-003A–G (bootstrap, configuración transaccional, ventana y umbral de métricas, lectura acotada, modelo de parches sintético, mutaciones deterministas y ciclos del host) e INTEROP-001–004 (broker, dos DLL sintéticas, contrato de compatibilidad y tokens por generación). El registro por rangos se conserva. Los hosts cargan artefactos de prueba propios y el test de archivo crea un fixture temporal. Próximo paso: ejecutar la matriz completa Win32 contra este árbol sin cambios.
