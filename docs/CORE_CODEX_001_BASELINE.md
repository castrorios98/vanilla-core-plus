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
