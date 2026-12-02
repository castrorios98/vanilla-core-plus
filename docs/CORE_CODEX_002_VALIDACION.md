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

## Checkpoint 4 · Artefactos y Actions

`dumpbin /headers` confirmó PE32 i386 (Magic 0x10B, Machine 0x014C) en el ASI, los dos hosts y las dos DLL sintéticas de cada configuración. `dumpbin /exports` confirmó exactamente `InitializeASI`, `VcpGetBootstrapLog` y `VcpGetBootstrapStatus` en ambos ASI. `dumpbin /dependents` identificó KERNEL32 y los runtimes de MSVC/UCRT; Debug usa `MSVCP140D.dll`, `VCRUNTIME140D.dll` y `ucrtbased.dll`.

| ASI local | SHA-256 |
|---|---|
| Release | `333a066d4fa9bc18a933f2901458853f541ae60961b05468c0964325a65f32e2` |
| Debug | `091ba32e0671988d98b1e9ddd66dc9a1c0766f8f603142a33289759663c175b9` |

[Actions 46964271885](https://github.com/castrorios98/vanilla-core-plus/actions/runs/46964271885) concluyó con éxito. Los cuatro logs muestran checkout del SHA exacto. Se verificaron los recuentos y nombres contra los resultados locales.

| Job | Resultado verificado en su log |
|---|---|
| [MSVC Win32 Release](https://github.com/castrorios98/vanilla-core-plus/actions/runs/46964271885/job/143760647333) | 8/8, mismos nombres que local |
| [MSVC Win32 Debug](https://github.com/castrorios98/vanilla-core-plus/actions/runs/46964271885/job/143760646304) | 8/8, mismos nombres que local |
| [C++17 portable](https://github.com/castrorios98/vanilla-core-plus/actions/runs/46964271885/job/143760647413) | 5/5 |
| [Linux ASan/UBSan](https://github.com/castrorios98/vanilla-core-plus/actions/runs/46964271885/job/143760647221) | 5/5 |

Actions no publicó artefactos. Los hashes identifican los ASI de esta compilación local y no se pudieron comparar con binarios de CI. Los logs Linux verifican resultados de CI, no ejecuciones locales. Siguiente: revisión estática y brechas del protocolo.

## Checkpoint 5 · Revisión estática, brechas y correcciones propuestas

### Componentes reconciliados

- **Inicialización:** [`asi_entry.cpp`](../src/asi_entry.cpp#L21) cambia atómicamente de NotRun a InProgress y publica un estado terminal. DllMain se limita a desactivar notificaciones de hilos. No hay huellas aprobadas. El smoke host verifica el estado previo a init, ocho inicializadores concurrentes, log acotado y truncado, llamada repetida, retorno de FreeLibrary y reset al recargar.
- **Configuración y métricas:** [`config.cpp`](../src/config.cpp#L84) consolida el staging tras validar el esquema completo. Tests cubren defaults tras errores tardíos y valores activos, además de mutaciones. [`frame_time_window.cpp`](../src/frame_time_window.cpp#L16) valida capacidad 30–3600, limpia historial al cambiarla, rechaza muestras inválidas y usa `> 1000.0/30.0`. Hay cobertura de wrap, percentiles y fronteras representables. El ASI pasivo todavía no carga el INI, no aplica la ventana ni conecta una fuente de métricas. Por tanto, las pruebas validan utilidades, no recarga o medición de extremo a extremo.
- **Registro y cambios de bytes:** [`patch_registry.cpp`](../src/patch_registry.cpp#L27) conserva intervalos semiabiertos, overflow, solapamientos, ownership y mutex. [El modelo](../tests/patch_model.hpp#L66) prueba compensación y bloqueo terminal solo sobre buffers sintéticos. No se enlaza al ASI. No hay evidencia ni autorización de protección de páginas, identidad de imagen cargada, conflictos nativos o reversión en código en ejecución.
- **Interoperabilidad:** [el broker](../src/tick_broker.cpp#L4) es de hilo único, con tokens ligados a generación y serial, rechazo de reentrada y cierre con clientes vivos. [ABI v2](../tests/interop/test_abi.h#L1) es de prueba y exige callback sin excepciones y detach previo a FreeLibrary. Los dos órdenes y tokens viejos/ajenos están cubiertos; el ASI no exporta el broker. No se probó compatibilidad con mods reales o ABI de producción.

### Hallazgos y siguientes comprobaciones

| Hallazgo comprobado o límite | Corrección o prueba propuesta |
|---|---|
| El [job portable](../.github/workflows/ci.yml#L12) usa `--config Release` sin `CMAKE_BUILD_TYPE` con el generador Linux de una sola configuración. El log acredita 5/5 portables, pero ese argumento no selecciona un Release optimizado allí. Los jobs MSVC sí seleccionan Release y Debug, y el job sanitizado fija Debug. | Fijar `-DCMAKE_BUILD_TYPE=Release` en Configure y verificar los flags en el log. Aplicar también la política de advertencias a los targets de tick e interop, que no la declaran. |
| [El host](../tests/asi_smoke_host.cpp#L90) registra el número de handles sin criterio de fallo. 71→71 fue una observación repetida en ambas configuraciones, no prueba de ausencia de fugas. Comprueba el retorno de FreeLibrary y el reset del módulo; no perfila memoria privada ni mide coste de arranque representativo. | Añadir una regresión de recursos con varias ventanas tras calentamiento y un criterio basado en mediciones, además de medir el coste y pico de memoria con fixtures de distintos tamaños. |
| [El inspector](../src/host_executable_win32.cpp#L60) usa lectura síncrona de hasta 32 MiB en bloques de 64 KiB y comprueba EOF/tamaño final. El test cubre archivo vacío, bloqueado, malformado, inexistente y caso nominal, pero no fuerza fallo de asignación, fallo de lectura a medio archivo, EOF prematuro ni cambio de tamaño. El ASI no tiene una prueba integrada del estado InspectionFailed. El documento histórico BOOT-001 describe mapeo; el código actual y CORE-003C describen lectura acotada. | Inyectar fallos en una ruta de pruebas aislada y comprobar limpieza, estado terminal inerte y ausencia de reintento implícito. Añadir fronteras del tamaño máximo. Aclarar el alcance histórico de BOOT-001 en la documentación activa. |
| [El host interop](../tests/interop/host.cpp#L21) tiene guardas de hilo para registro y retirada, pero sus escenarios pasan por el hilo propietario. No prueba rechazo desde otro hilo ni la recuperación de un detach rechazado antes de descargar. | En el host sintético, verificar rechazo sin cambios al invocar esas guardas desde otro hilo, luego completar detach en el hilo correcto. Validar reinicio real del proveedor y generación única antes de fijar una ABI de producción. Mantener fuera de alcance el SDK y los mods instalados. |
| La inspección PE protege los límites de cabeceras y tabla de secciones. No valida el mapa de secciones como oráculo de seguridad para parcheo. El candidato no tiene un loader real probado. | Mantener identificación de archivo separada de validación de imagen cargada. Ejecutar un loader compatible de versión fijada en host externo a GTA y revisar contrato, recursos, fallo de init y descarga. |

### Estado pre-GTA en el SHA 19530ec

1. **Arquitectura: pendiente.** Reconciliación pasiva comprobada; falta evidencia del loader y de compatibilidad pertinente.
2. **Portables: pendiente.** CI portable y ASan/UBSan verificados; queda fijar y verificar Release portable y cubrir los fallos descritos.
3. **Windows x86: bloqueada para aprobación.** Suite y host sintético verdes; falta loader compatible fuera de GTA y completar la evidencia de fallos y recursos.
4. **Seguridad de parches: pendiente antes de cualquier módulo activo.** Evidencia solo sintética. No se activa ningún parche.
5. **Auditoría del candidato: pendiente de cierre.** Esta revisión es evidencia del SHA exacto; quedan pendientes las correcciones, revalidación y la identidad del eventual artefacto distribuible.
6. **Autorización GTA: bloqueada.** No se solicita con estas brechas abiertas.

No hubo fallos de compilación ni de CTest. La única modificación en la rama de validación es este informe. No se duplicó desarrollo, modificó código funcional, fusionaron ramas, activaron parches ni accedió a GTA. CORE-003 #8 sigue abierto. **NO APROBADO PARA INSTALAR EN GTA.**
