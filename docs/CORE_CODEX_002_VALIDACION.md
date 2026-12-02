# CORE-CODEX-002 · Validación independiente de CORE-003

## Checkpoint 1 · Alcance y SHA

2 de diciembre de 2026 (Costa Rica). Seguimiento de [CORE-003, issue #8](https://github.com/castrorios98/vanilla-core-plus/issues/8).

Se leyeron TASKS.md, PROJECTS.md y AGENTS.md del Hub, AGENTS.md de Core en el candidato y en main y el [protocolo pre-GTA vigente en main](https://github.com/castrorios98/vanilla-core-plus/blob/main/docs/PROTOCOLO_VALIDACION_PRE_GTA.md), que no está en el árbol del candidato. GitHub confirmó que `chatgpt/interop-core-003` apunta al SHA requerido `19530ec8215f404ae47975b2426207526abf5b78`. Se creó `codex/core-003-validation` desde ese SHA.

CMake registra ocho pruebas Win32 con ASI y BUILD_TESTING activos, y el candidato ya contiene el núcleo, bootstrap, broker, host sintético y modelo de parches en pruebas. Próximo paso: checkout aislado del SHA exacto y confirmación del alcance integrado. No se ejecutaron pruebas todavía. Estado pre-GTA: **no aprobado**.

## Checkpoint 2 · Checkout y alcance integrado

El checkout limpio `work/core-003-validation/source`, en rama local `codex/core-003-validation`, confirma el SHA exacto `19530ec8215f404ae47975b2426207526abf5b78`. Git HTTPS funcionó con OpenSSL y verificación de certificados activa, sin ajustes persistentes.

Desde CORE-002 `d09cfd67` hay 11 commits y 39 rutas cambiadas. Ya existen CORE-003A–G (bootstrap, configuración transaccional, ventana y umbral de métricas, lectura acotada, modelo de parches sintético, mutaciones deterministas y ciclos del host) e INTEROP-001–004 (broker, dos DLL sintéticas, contrato de compatibilidad y tokens por generación). El registro por rangos se conserva. Los hosts cargan artefactos de prueba propios y el test de archivo crea un fixture temporal. Próximo paso: ejecutar la matriz completa Win32 contra este árbol sin cambios.

## Checkpoint 3 · Ocho pruebas locales por configuración

Se configuró el SHA exacto con CMake y CTest 3.31.6-msvc6, MSVC 19.44.35230.0, MSBuild 17.14.60, SDK 10.0.26100.0 y `cmake -G "Visual Studio 17 2022" -A Win32 -DBUILD_TESTING=ON -DVCP_BUILD_ASI=ON`. La compilación se hizo fuera del árbol fuente. En cada configuración se cotejó el manifiesto `ctest --show-only=json-v1` con la lista esperada y se ejecutó `ctest -C <config> --verbose --output-on-failure --no-tests=error`. Los archivos temporales de pruebas quedaron aislados en la carpeta de trabajo.

| Prueba | Release | Debug |
|---|---|---|
| vcp_asi_load_unload | Aprobada | Aprobada |
| vcp_host_file_tests | Aprobada | Aprobada |
| vcp_core_tests | Aprobada | Aprobada |
| vcp_tick_tests | Aprobada | Aprobada |
| vcp_interop_host | Aprobada | Aprobada |
| vcp_boot_tests | Aprobada | Aprobada |
| vcp_patch_model_tests | Aprobada | Aprobada |
| vcp_parser_mutation_tests | Aprobada | Aprobada |

**Release 8/8 (1,28 s)** y **Debug 8/8 (0,57 s)**, ambas con salida 0. Cada host registró 20 ciclos medidos tras calentamiento, con 71 handles antes y después. Las dos DLL sintéticas aprobaron en ambos órdenes, con desregistro, recarga y rechazo de duplicados. Se ejecutaron 8.192 mutaciones y 512 truncamientos de PE por configuración, semilla `C0DEC003`, con 404 PE y 42 INI aceptados en cada ejecución. El checkout siguió limpio. Los tiempos incluyen el arranque de las pruebas y no son mediciones de rendimiento del juego. Siguiente: comprobar artefactos y contrastar con Actions.
