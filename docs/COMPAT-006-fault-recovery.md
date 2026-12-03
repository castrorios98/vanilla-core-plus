# COMPAT-006 · Fallos y recuperación del coordinador

## Checkpoint 0. Alcance y base

Base exacta COMPAT-005 `1f773d0b944c816e58dcc819374581ac862cd617`. Rama aislada `codex/compat-006-fault-recovery` verificada. Se leyeron AGENTS, WORKFLOW, TASKS, PROJECTS y el protocolo pre-GTA. COMPAT-005 informó 14/14 por configuración. Este checkpoint no incluye ejecuciones nuevas. Alcance exclusivo de pruebas del gateway, coordinador y consumidores de host, con ASI desactivado. Sin cambios funcionales, hooks, GTA ni merge. El Hub muestra turno liberado y CLI en pausa. Se reservará el turno propio antes de compilar.

## Checkpoint 1. Revisión de cobertura y reserva

Se revisaron el gateway ABI, los fixtures de coordinador y consumidores, el host binario C/C++ y el adaptador Traffic. Ya cubren tamaños, reservado no cero, duplicados, ambigüedad inicial, hilo incorrecto, alta parcial con retirada ocupada, reinicio normal, retirada, referencias a un proveedor liberado y agotamiento de serial/generación. Se amplía exclusivamente la cobertura de tres combinaciones:

1. Altas inválidas por punteros nulos, consumidor o generación cero, callback nulo y fase fuera de rango. Verificar que la salida no cambia ni se ocupa capacidad. Distinguir la capacidad de una fase del agotamiento de serial ya cubierto.
2. Retirada cooperativa de un consumidor ya activo durante ambigüedad, mientras otro permanece registrado. Verificar que un reinicio rechazado no avanza la época al recuperar el proveedor único y que el consumidor retirado queda inerte al reanudar.
3. Reutilización de slot y de serial entre generaciones. Verificar que un token retirado no puede quitar al consumidor actual, incluso si el número de serial coincide en otra generación.

Búsqueda local sin instalaciones: no se encontró Clang/clang-cl, GCC/MinGW ni Zig en PATH ni Clang o MinGW Win32 en las ubicaciones habituales de Visual Studio, LLVM y MSYS2. No había procesos cl, cmake o MSBuild visibles al repaso. Se reserva un job en serie para la validación una vez publicadas las pruebas. Sin ejecuciones aún.

## Checkpoint 2. Controles preparados

Se añadió una sola prueba CTest, `vcp_abi_fault_recovery_tests`, en el bloque de pruebas Win32 x86. Reutiliza el gateway y el coordinador de referencia. Los controles verifican rechazo sin cambios y sin consumo de capacidad, aislamiento entre mapa y tick, reutilización de slot dentro de una generación y del mismo serial en otra, y reinicio interrumpido por ambigüedad mientras se desconecta cooperativamente un consumidor. Se comprueba la entrega efectiva al consumidor que permanece. Se preservaron las pruebas existentes. La revisión estática del diff confirmó que solo se añade el ejecutable de pruebas y su registro. Se comprobó nuevamente el turno en TASKS. Sin pruebas ejecutadas todavía.

## Checkpoint 3. Matriz final Win32 x86

Código probado con checkout limpio `2c4959c97f78a1444e288cd88594a7e554b27d71`. MSVC 19.44.35230.0, CMake 3.31.6-msvc6, Windows SDK 10.0.26100.0, generador Visual Studio 17 2022 con `-A Win32 -DBUILD_TESTING=ON -DVCP_BUILD_ASI=OFF`. Compilación en serie con `cmake --build <build> --config <config> --parallel 1 -- /nodeReuse:false`. CTest verificó antes el registro de 15 pruebas por configuración, y después ejecutó la suite completa con `--no-tests=error --verbose --output-on-failure`. Build y CTest terminaron con código 0.

| Configuración | CTest | Tiempo total |
| --- | ---: | ---: |
| Release | 15/15 | 2,27 s |
| Debug | 15/15 | 1,61 s |

Aprobaron el ejecutable nuevo y las catorce regresiones previas, incluidas las de ABI C/C++, los hosts de consumidores y el adaptador Traffic pasivo. Ambos logs confirman que los registros inválidos preservan capacidad, los tokens caducados preservan suscripciones activas y la retirada durante ambigüedad conserva la época hasta un reinicio válido. El diff de implementación solo toca CMake dentro del bloque de tests y añade el archivo de la prueba.

`dumpbin` confirmó que `vcp_abi_fault_recovery_tests.exe` es PE32/i386 en ambas configuraciones. SHA-256 de esta compilación local:

| Configuración | Hash |
| --- | --- |
| Release | `C262CBAE8CE192E47F46D735568367E31B80F40D2387D6F4C31E942A0ECED139` |
| Debug | `E4BC15499C069DCB6CB843790FA3A1A373DABAA3C01A4B1046FC98DC0B4B6D55` |

Se verificó que el árbol de build contiene cero ASI. Los escenarios modelan retirada cooperativa y fallos de coordinación en el host aislado. Quedan fuera la descarga forzada y cualquier medición o integración en GTA. No se encontró segundo compilador local compatible en las ubicaciones revisadas y no se instaló ninguno. Se liberó el turno de compilación.
