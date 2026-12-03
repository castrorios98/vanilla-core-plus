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

## 5. Validación y auditoría del candidato exacto

**SHA probado** `b809f5b19a652fa37b7c2f7f5f0e2dd6d63f3131`. Árbol local reconstruido `9941f627727df46f7e4d3940726c3cf026447ab2`, verificado a partir del árbol probado de CORE-013 y de los blobs del delta remoto. CMake 3.31.6-msvc6, MSVC 19.44.35230.0, SDK 10.0.26100.0. La matriz final recompiló incrementalmente el cambio de Traffic sobre la primera compilación completa.

| Prueba | Release Win32 x86 | Debug Win32 x86 |
| --- | --- | --- |
| CTest completo, incluida resiliencia | 27/27, 1,87 s | 27/27, 3,07 s |
| Modelo CORE-015 | 52 comprobaciones | 52 comprobaciones |
| Layout del contrato en C | salida 0 | salida 0 |
| Host binario privado | 136 comprobaciones | 136 comprobaciones |

Medianas por ventana de 40 000 llamadas (7 ventanas) en el mismo host. Release: **5,6 ns/frame autónomo**, **25,5 ns/frame por DLL** (peores medias de ventana 7,0 y 25,7 ns). Debug: **23,1 y 142,1 ns/frame** (23,3 y 145,5 ns). Cada serie verificó el número exacto de muestras. Se midió una llamada y un sampler trivial en el host, sin representar coste de Traffic real ni frametime.

La inspección binaria confirmó PE32/i386 del host, receptor y ASI, y ninguna importación estática del receptor desde el host. El receptor sólo exporta `VcpCoopQuery` y `VcpCoopFixtureConfigure`. El ASI mantiene sus tres exports de diagnóstico `InitializeASI`, `VcpGetBootstrapLog` y `VcpGetBootstrapStatus`. El receptor importa KERNEL32 y runtimes MSVC/UCRT de su configuración. Los binarios permanecen en el directorio aislado.

| Binario | SHA-256 Release | SHA-256 Debug |
| --- | --- | --- |
| Receptor DLL | `b5d9b35c11ce8489eb39085c1a501eacbda32c15e8cf459a5c6b7e043bb7e195` | `a9904e6ff434b49b11a237e30df8aa958e9ee3c2724100ad501d838012a2ad56` |
| Host EXE | `8f927c61379abe9fdfce91aea2b8a621f7ad2bf3bc11ff672f3f013a6c9f7189` | `a1da653684f218ff235448b8c448bcc9c65bb961ffa17d28eea0e1e6f58dc2a5` |
| ASI diagnóstico | `e79e0bcc1f24704a85b3ca25da7c2e277bbb36c925f888ee16437299ee50fddd` | `fb0fc564d85d996779547231c94da7fd932c1bc45d90c60305ef69d98c73c6c4` |

Revisión del SHA exacto contra `8ffb8d52`: los targets existentes conservan sus fuentes y el archivo de configuración agrega targets bajo `BUILD_TESTING`. Se conserva el protocolo CORE-013 y el modelo Claude intacto. Se comprobaron validación antes de mutar, rechazo de lease anterior, salida sin callback durante drenaje, conservación de la marca de frame y ausencia de rutas de datos de juego. El perfil, revisión o cadena incoherente detienen la entrega; el segundo enlace sólo revoca si presenta una acreditación sintética válida en el mismo contexto y compite por ese enlace. El manifiesto es una decisión de confianza cooperativa del host. Los tests no acreditan módulos nativos, punteros hostiles, un loader real ni una frontera de reinicio instalada. La consulta de Actions por push no devolvió ejecuciones para este SHA.

```text
cmake -S . -B build-win32 -G "Visual Studio 17 2022" -A Win32 -DBUILD_TESTING=ON -DVCP_BUILD_ASI=ON -DVCP_BUILD_RESILIENCE_TESTS=ON
cmake --build build-win32 --config Release --parallel 2
ctest --test-dir build-win32 -C Release --output-on-failure --no-tests=error
cmake --build build-win32 --config Debug --parallel 2
ctest --test-dir build-win32 -C Debug --output-on-failure --no-tests=error
```

CORE-016 queda validado en host. La autorización nativa sigue bloqueada por COMPAT-012, incluida la titularidad del aviso, evidencia de cadena y loader y la revisión independiente previa a GTA. Traffic conserva su ejecución autónoma. Sin acceso a GTA, hooks nativos modificados, merge ni Copilot CLI.
