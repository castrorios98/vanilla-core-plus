# CORE-016 · Contrato cooperativo privado Traffic/Core

## 1. Reserva y reconciliación

[Core #13](https://github.com/castrorios98/vanilla-core-plus/issues/13). Rama `codex/core-016-private-traffic-host` desde CORE-013 `8ffb8d52be6ebfb6568b23e6764eb74ef3d2766f`. COMPAT-012 `94aa1a4e30c802d83ee11385ec95e118bafc274f` es ancestro directo de esa línea. CORE-015 `d55fc6b6ed22b33a18b6558f8fbda171b3ee67c8` diverge de ella. Se incorporará su máquina cooperativa por cambios acotados, preservando el protocolo y los controles CORE-013, sin fusionar ramas.

COMPAT-012 separa producción, admisión, publicación, invalidación y retirada. La prueba nueva será un enlace binario Win32 x86 entre la vía de Traffic del host y un receptor DLL de Core, con ABI privada y manifiesto sintético. Se revisarán el segundo enlace, `Stale` y el evento inicial. Sin escribir hooks, aplicar modificaciones nativas, acceder a GTA, activar CLI ni compilar en esta etapa. El turno Win32 se tramitará por el Hub antes de la matriz.

## 2. Contrato publicado y límites de titularidad

El [SDK fijado](https://github.com/juicermv/plugin-sdk/blob/3aee1bfbfac78252cd4e64da59a6a811a2b9ada1/shared/Events.cpp#L20-L25) declara el aviso primario `restartGameEvent`. COMPAT-010 documenta a SilentPatchSA 1.1.34.1 como participante que encadena ambos sitios de reinicio. Esa evidencia identifica un participante del código verificado, sin acreditar titular único, orden efectivo ni un emisor de todas las rutas. [Compatibilidad verificada en disco](COMPAT-010-native-verification.md). COMPAT-012 acredita el registro de `sample` en el dispatcher de Traffic en `a97160a`; en esta sesión la relectura directa de ese archivo no estuvo disponible. Traffic sigue siendo candidato a titular de su propia publicación, no del aviso nativo ni de eslabones ajenos. No hay manifiesto para producción.

El candidato de implementación `9ec4b80226fe7c9e1f2d9a68ef9e5ff94a918292` conserva byte por byte el modelo y las pruebas CORE-015, y añade un receptor DLL y una ruta Traffic en el ejecutable host. El contrato C privado 1.0 comparte el convenio x86 y los códigos de la ABI existente; la ABI pública, la DLL de producción y los proyectos Traffic permanecen fuera del cambio. La tabla valida tamaño, versión, proyecto, identidad y cobertura. Sólo el fixture inicializa un manifiesto sintético; el estado se publica una vez desde el hilo propietario. El registro falso, incompleto o de generación ajena no revoca una sesión válida.

Una retransmisión exacta del segundo enlace devuelve `Duplicate` sin modificar la sesión. Un conflicto admisible de la misma autorización revoca y comienza drenaje. Una generación diferente mientras hay sesión devuelve `Busy`. `Stale` significa que esa operación no se ejecutó; no habilita fallback. Sólo la confirmación de `detach` lo habilita. En el wire la primera época anuncia `SessionStart`; `Restart` queda reservado para una frontera observada. Las notificaciones repetidas en transición no multiplican la época. La ruta autónoma permanece disponible si no hay proveedor o la admisión se rechaza, y conserva el último frame consumido al retirar el enlace.

Un enlace conoce un callback de Traffic y su contexto prestados. Se conservan hasta retirar con confirmación; el host mantiene cargada la DLL durante ese período. Se rechazan reentradas e hilo ajeno. Una excepción C++ del callback se contiene en el receptor y revoca la sesión. El contrato exige punteros válidos y cooperación entre módulos del mismo proceso. El tramo de frame tiene trabajo constante, sin asignación, registro de I/O ni mutex por frame. Prepara controles C/C++, positivos y negativos, y un microbenchmark de comparación del mismo host. Pruebas pendientes.

## 3. Primera matriz Win32 x86

`9ec4b80226fe7c9e1f2d9a68ef9e5ff94a918292`, MSVC 19.44.35230.0 y Windows SDK 10.0.26100.0. Release y Debug 27/27 (4,46 s y 4,35 s). Modelo CORE-015: 52 comprobaciones. Host binario: 134 comprobaciones, incluido rechazo de identidad/tamaño/versión, hilo ajeno, reentrada, conflicto, drenaje y excepción de callback. Medianas por ventana Release: 7,0 ns/frame autónomo frente a 25,8 ns/frame enlazado; Debug 24,3 y 146,5 ns. Siguiente paso: pasar la observación de cambios de evidencia por la propia ruta de Traffic y demostrar en ella el drenaje y retorno autónomo; repetir la matriz sobre el SHA final.

## 4. Revocación ejercitada desde Traffic

`b809f5b19a652fa37b7c2f7f5f0e2dd6d63f3131` añade la llamada de observación de evidencia al fixture de Traffic. Con una revisión distinta, el receptor revoca, Traffic pasa a drenaje y un nuevo frame queda sin muestra hasta la confirmación de baja. El siguiente frame autónomo se procesa una vez. El cambio sólo toca la ruta de pruebas de Traffic y su control; el código del receptor no cambió. Se verificaron los blobs publicados y se repetirá toda la matriz con la misma reserva.
