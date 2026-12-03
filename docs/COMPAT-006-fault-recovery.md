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
