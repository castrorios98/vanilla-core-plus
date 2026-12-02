# CORE-CODEX-003 · Endurecimiento de CORE-003

## Checkpoint 0 · Reserva y alcance

2 de diciembre de 2026 (Costa Rica). Base exacta: `19530ec8215f404ae47975b2426207526abf5b78`. Rama: `codex/core-003-hardening`. Responsable: Codex Desktop. Seguimiento: [CORE-003 #8](https://github.com/castrorios98/vanilla-core-plus/issues/8).

Instrucciones del Hub, WORKFLOW, TASKS, PROJECTS y protocolo pre-GTA de Core revisados. Checkout aislado y SHA verificado. El trabajo se limita a CI/advertencias, fallos de lectura y bootstrap, pruebas de hilo y recuperación, pruebas de recursos y revalidación. API y comportamiento pasivo se preservan. No se detectaron procesos locales de compilación en la comprobación inicial. Se reserva un turno de compilación aislada, con un job local como máximo. No se ejecutaron pruebas en este checkpoint. Loader externo y auditoría independiente quedan para después. Estado pre-GTA: no aprobado.

## Checkpoint 1 · Release portable y advertencias

El job Linux portable fija `CMAKE_BUILD_TYPE=Release`. Los cuatro jobs pasan `--no-tests=error` a CTest y el workflow incluye la rama de endurecimiento. CMake usa la misma política de advertencias estrictas para los objetivos existentes, incluido el broker y los tres binarios del host interop. Las comprobaciones de pruebas siguen activas con NDEBUG. Se revisó el diff. MSVC Win32 Release compiló los objetivos afectados con `--parallel 1`, y `vcp_tick_tests` y `vcp_interop_host` pasaron (2/2, salida 0). El contraste Linux queda para la matriz del último cambio funcional. Siguiente: inyección de fallos de archivos y bootstrap aislados.

## Checkpoint 2 · Lectura, asignación, tamaño e inicialización

Se extrajo el algoritmo de lectura acotada a un encabezado interno para ejercitarlo con un lector inyectado. El adaptador Win32 conserva apertura de solo lectura, RAII, tope de 32 MiB, bloques de 64 KiB y verificación de EOF y tamaño final. La API y el DllMain no cambian. Se probaron tamaño ausente, cero, límite y límite+1, asignación fallida, fallo tras el primer bloque, EOF temprano, recuento imposible, fallo/bytes en EOF y tamaño final cambiado o indisponible. Los casos previos con archivos reales se conservaron.

Una DLL de pruebas separada compila el mismo punto de entrada con un inspector que falla en la primera llamada y tendría éxito si se lo reintentara. Ocho inicializadores y la repetición mantienen InspectionFailed y su diagnóstico. El ASI distribuible conserva el inspector real y no incluye esa inyección. Se revisó el diff. MSVC Win32 Release con un job y CTest dirigido pasaron ambos grupos (2/2, salida 0). Siguiente: guardas de hilo y recuperación de clientes.

## Checkpoint 3 · Rechazo desde otro hilo y recuperación

En ambos órdenes de carga, una DLL intenta registrarse desde otro hilo. Debe ser rechazada sin ocupar un slot ni alterar el contador; el registro posterior desde el hilo propietario debe funcionar. Tras registrar ambos clientes, se prueba un detach desde otro hilo: el token sigue vigente y ambos reciben el siguiente tick. El hilo propietario realiza el detach correcto, comprueba la ausencia de callbacks después de descargar, vuelve a cargar el cliente y completa el cierre. Las operaciones se sincronizan mediante join en el host sintético. Se añadieron dependencia explícita de Threads y timeout CTest de 60 s. No se modifican el ABI ni el broker.

Se revisó el diff. Win32 Release, build serial y `vcp_interop_host` pasaron (1/1, salida 0). Siguiente: recursos y ciclos de carga/descarga.

## Checkpoint 4 · Recursos, memoria y descarga

El host calienta ambos módulos con 20 ciclos por módulo y luego mide tres ventanas de 20 ciclos por módulo (60 ciclos medidos por módulo). Cada ciclo comprueba el estado de inicialización y que la región de imagen desaparezca tras FreeLibrary, mediante VirtualQuery dentro del proceso de pruebas. Se mide handles, memoria privada, working set y pico de compromiso en puntos equivalentes, sin módulos cargados ni hilos de prueba activos. El criterio de regresión de handles usa el valor del propio proceso tras calentamiento; cada muestra posterior debe quedar como máximo en esa línea base. Los contadores de memoria son observaciones, sin un umbral global arbitrario; la desaparición del mapeo sí se exige en cada descarga.

Win32 Release compiló en serie y el smoke dirigido pasó (1/1, salida 0): handles 71/71/71/71; memoria privada 1.196.032/1.212.416/1.212.416/1.212.416 bytes. Se revisó el diff. Siguiente: validar todas las pruebas sobre este commit en Win32 Release y Debug y contrastar la matriz Actions.
