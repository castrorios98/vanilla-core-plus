# CORE-CODEX-001 · Validación de CORE-003

## Checkpoint 1 · Alcance y referencias

2 de diciembre de 2026 (Costa Rica). Seguimiento de [CORE-003, issue #8](https://github.com/castrorios98/vanilla-core-plus/issues/8).

- Se leyeron las instrucciones vigentes del Hub, los `AGENTS.md` de Core en `main`, `core-002` y `boot-001`, y el [protocolo pre-GTA](https://github.com/castrorios98/vanilla-core-plus/blob/main/docs/PROTOCOLO_VALIDACION_PRE_GTA.md).
- GitHub confirmó `core-002` en `d09cfd67a126b0585bcab499ce06e668bd80b714` y `boot-001` en `8149dec94b693f2e37566a716bfa55137b8baabd`. La rama `codex/core-003-baseline` se creó desde el SHA autorizado de `core-002`.
- El primer intento de Git HTTPS falló con código 128 al conectar con `github.com:443`. Se solicitó y concedió permiso de red para obtener el checkout aislado. Queda pendiente comprobar el resultado del nuevo intento.
- Pruebas de Core ejecutadas en este checkpoint: ninguna. Próximo paso: obtener y verificar el checkout exacto, revisar su configuración de compilación y ejecutar las pruebas existentes fuera de GTA.

Alcance: diagnóstico y documentación. Estado pre-GTA: **no aprobado**.

## Checkpoint 2 · Error TLS en Git directo

Con el permiso de red concedido, el primer intento de `git clone` terminó con código 128 y `schannel: AcquireCredentialsHandle failed: SEC_E_NO_CREDENTIALS (0x8009030e)`. La carpeta de trabajo se creó, pero no se obtuvo un checkout ni se ejecutaron pruebas. Próximo paso: reintentar Git HTTPS con su backend OpenSSL para esta operación y verificación de certificados activa.

## Checkpoint 3 · Checkout exacto obtenido

`git clone` y `git fetch` funcionaron con `http.sslBackend=openssl` y `http.sslVerify=true` aplicados a cada comando. No se guardaron cambios de configuración de Git ni se desactivó la validación TLS. Se verificaron localmente ambas referencias remotas y que la rama local `codex/core-003-baseline` tiene el HEAD autorizado `d09cfd67a126b0585bcab499ce06e668bd80b714` con árbol limpio. El checkout está en `work/core-003-baseline/source`. Próximo paso: revisar la configuración y ejecutar las pruebas existentes.

## Checkpoint 4 · Baseline MSVC Win32 de CORE-002

SHA probado: `d09cfd67a126b0585bcab499ce06e668bd80b714`. CMake/CTest 3.31.6-msvc6, MSVC 19.44.35230.0, Visual Studio 17 2022, SDK 10.0.26100.0. Se configuró fuera del árbol de fuentes con `-A Win32 -DBUILD_TESTING=ON -DVCP_BUILD_ASI=ON`. Se ejecutó `cmake --build <build-core> --config <config>` y `ctest --test-dir <build-core> -C <config> --output-on-failure --no-tests=error`. CMake descartó sus sondeos de pthread en Windows y detectó Threads correctamente.

| Configuración | Construcción y CTest | ASI local, PE32 i386, SHA-256 |
|---|---|---|
| Release | Correcta. `vcp_core_tests` 1/1, 0,10 s total | `808c560c8a0bba2f1101c269139604ed5d7dc7e12edb25a66b104e8f63519664` |
| Debug | Correcta. `vcp_core_tests` 1/1, 0,08 s total | `f5ce9d5b5add81d026352ac53e784df77b8679106f064dfb53513d0cc94b465e` |

Se comprobó el encabezado PE de ambos binarios y el árbol de fuentes siguió limpio. CORE-002 no registra host de carga. Próximo paso: inspeccionar y probar el host existente de BOOT-001 en un árbol separado y con su propio ASI.

## Checkpoint 5 · Host aislado de BOOT-001

Se verificó `8149dec94b693f2e37566a716bfa55137b8baabd` en un worktree separado (`source-boot`, HEAD separado) y se repitieron los comandos MSVC Win32 en `build-boot`. CTest aprobó `vcp_asi_load_unload` y `vcp_core_tests`: **2/2 en Release (0,20 s)** y **2/2 en Debug (0,16 s)**. El host carga únicamente el ASI de su build, resuelve las tres exportaciones, comprueba que LoadLibrary no inicializa, invoca InitializeASI desde ocho hilos, comprueba UnrecognizedBuild y el log, y llama a FreeLibrary. El test existente no comprueba el valor de retorno de FreeLibrary.

Se comprobó que host y ASI son PE32 i386. SHA-256 de los ASI: Release `a6235244be21572ed78730430c4d6d75008ac69f427382e883c542b69abfb8bd`; Debug `1f3feee8d08fbde383cabc140abbdda3718996f6e2f71a72a24e63b5bbab05a6`. Ambos árboles siguen limpios. El host cubre solo BOOT-001; no ejercita un loader de terceros ni demuestra que exista un candidato integrado. Próximo paso: comparar ambos lados del ancestro común y documentar el plan.

## Checkpoint 6 · Diferencias verificadas y plan de integración

La comparación local de `d09cfd67a126b0585bcab499ce06e668bd80b714` con `8149dec94b693f2e37566a716bfa55137b8baabd` encontró el ancestro común `39371637008bbf4a9efe2f3cbafee14ee2042d7e`. Desde ese ancestro, CORE-002 tiene cinco commits propios y BOOT-001 siete. La comparación directa muestra 20 rutas distintas. El diff, ambas suites, el [issue #8](https://github.com/castrorios98/vanilla-core-plus/issues/8) y la [matriz de aceptación](https://github.com/castrorios98/vanilla-core-plus/blob/eec76a1846750cc43a229ce4bfeb6bb007316fd4/docs/REVISION_DEEPSEEK_PRUEBAS_PRE_GTA_2026-12-01.md) sustentan el siguiente plan.

| Área | Evidencia y criterio para integrar |
|---|---|
| Registro | CORE-002 incorpora intervalos semiabiertos, control de overflow y solapamiento, identificadores y propietarios, y tests de concurrencia. BOOT-001 conserva el registro anterior por dirección. Retener el registro y los tests de CORE-002. |
| Configuración | CORE-002 añade SchemaVersion obligatorio, límites y validación más estricta. El parser escribe en `result.config` antes de detectar todos los errores. Conservar la gramática y probar que cualquier error devuelve defaults completos y que el llamador inhibe toda activación. |
| Bootstrap | BOOT-001 incorpora las tres exportaciones, la inspección PE32 de un archivo mapeado en solo lectura, SHA-256 y un smoke host. CORE-002 solo desactiva las notificaciones de hilos en DllMain. Adoptar el bootstrap y los tests PE/SHA sin sustituir el núcleo de CORE-002. La huella del archivo en disco no identifica por sí sola el contenido de la imagen cargada. |
| Métricas | Ambas ramas comparan con 33.333 ms y usan capacidad fija 3600, aunque Config expone una ventana. Definir umbral estricto `> 1000.0/30.0`, respetar la capacidad validada y preservar el método de percentiles. No estimar FPS a partir de InitializeASI. |
| Build y pruebas | Las ramas difieren en CMake, CI y el archivo de tests común. Conservar Threads y las advertencias estrictas de CORE-002, añadir los objetivos de BOOT-001 condicionados a Windows x86 y consolidar la unión de las dos suites. Revisar el disparador de CI para la futura rama y fijar explícitamente la configuración en generadores de una sola configuración. |

### Orden de trabajo para una fase posterior autorizada

1. Partir del baseline exacto y portar cambios de BOOT-001 por componentes en commits revisables. Revisar cada diff, conservar ambas suites y mantener DllMain mínimo, init fuera del loader lock y un solo responsable del ciclo de vida. El host desconocido debe seguir inerte. Se contrastaron el [cargador de plugins](https://github.com/ThirteenAG/Ultimate-ASI-Loader/blob/3444a8a9be09f1d7da2a215e5619849007bac18c/source/loader/plugins/plugins.cpp#L61) y la [plantilla de callback](https://github.com/ThirteenAG/Ultimate-ASI-Loader/blob/3444a8a9be09f1d7da2a215e5619849007bac18c/source/plugins/PluginTemplate/PluginTemplate.cpp#L206) de UAL v10.1.0. La prueba local usó el host sintético. Quedan pendientes el loader compatible fuera de GTA y la matriz de compatibilidad con SilentPatch, MixSets, OLA, Proper Streaming, Project2DFX y Framerate Vigilante.
2. En commits separados, hacer transaccional el parser y ajustar las métricas. Probar errores tempranos y tardíos tras valores activos, ausencia y duplicación de versión, entradas inválidas y límites exactos. Probar `nextafter` a ambos lados del umbral, igualdad, valores no finitos, capacidad, wrap y percentiles. Medir el coste de snapshots antes de optimizarlos.
3. Repetir CTest portable y Win32 Release/Debug sobre el SHA integrado, con sanitizadores y fuzz acotado donde proceda. Preservar pruebas PE truncado/malformado y añadir fronteras SHA-256. Ampliar el host con ciclos de carga/descarga, verificación efectiva de `FreeLibrary`, tiempo límite, reinicialización, recursos e inyección de fallos de E/S. Verificar PE32, exportaciones, CI y SHA-256 del artefacto exacto.
4. Mantener los parches fuera de esta integración pasiva. Antes de cualquier módulo activo, diseñar y validar por separado en buffers sintéticos identidad de la imagen cargada, bytes esperados, rangos, propietario, conflictos y reversión condicionada. Si la compensación falla, marcar estado indeterminado y detener escrituras. Ninguna prueba de buffers autoriza modificar el juego.
5. Registrar evidencia por SHA y someter el candidato exacto a auditoría independiente. Solo tras resolver bloqueos y completar las puertas aplicables procede solicitar autorización explícita para una primera prueba pasiva y reversible en copia respaldada. PERF-001 y VIS-002 siguen separados.

### Cierre del diagnóstico

Se ejecutaron y verificaron únicamente los baselines Win32 ya descritos. No existe candidato integrado. Quedan pendientes la implementación del plan, su CI, pruebas portables ampliadas, loader externo, evaluación de compatibilidad, auditoría del candidato y autorización del propietario. No se modificó código funcional, no se activaron parches, no se fusionaron ramas y no se accedió a GTA. Estado pre-GTA: **no aprobado**.
