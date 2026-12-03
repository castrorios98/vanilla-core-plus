# COMPAT-003 · Contrato C Win32 y ciclo de vida

## Checkpoint 0 · Base y diseño

[Hub #3](https://github.com/castrorios98/vanilla-plus-hub/issues/3). Base probada `668051bd506ad3a612c0c9035189e2c43394e6f7`, rama `codex/compat-003-abi`. Se revisaron reglas del proyecto/Hub y protocolo pre-GTA, los fixtures v3 y el informe COMPAT-002. El cambio posterior de la rama previa es sólo documental. Se conservará el fixture anterior. La ABI candidata separará una tabla fija residente de direcciones y contextos de proveedores que pueden caducar. Descubrimiento no global, negociación y generación por valor, altas/bajas tipadas, detach cooperativo, validación del layout desde C y C++. El adaptador de referencia reutilizará el coordinador sintético. Ningún ASI o hook de juego. Aún sin código ni pruebas nuevos.

## Checkpoint 1 · Layout v1 fijado

Cabecera C Win32 i386 con cdecl, packing local restaurado, tipos de anchura fija, campos/unidades explícitos y controles de tamaños/offsets en C y C++. Tabla v1.0 de 28 bytes, descripción de proveedor y evento de 24, token de 16 y petición de 32. El token cruza por puntero; el proveedor se describe sólo por valor. No hay trace/snapshot públicos. El compilador C se habilita sólo para pruebas Win32 x86. Se mantiene el fixture v3 anterior.

MSVC x86 Release, pruebas dirigidas `vcp_abi_layout_c` y `vcp_abi_layout_cpp`: **2/2**, salida 0. C verificó también que el include restaura el packing del llamador. Siguiente: gateway residente y retiro seguro.

## Checkpoint 2 · Gateway residente y ciclo de vida

El gateway de referencia vive en el host y entrega una tabla copiada, sin puntero al proveedor. Descubrimiento de cero/un proveedor o ambigüedad; requeridos no disponibles fallan, opcionales desconocidos se ignoran. Las llamadas validan prefijos/espacio de salida, generación y sitio; salidas quedan intactas ante errores. La reserva del coordinador se conserva. La baja sólo se habilita en hilo propietario fuera de callbacks; la retirada del proveedor exige que no haya suscripciones. La búsqueda de tokens antiguos consulta la generación antes de resolver un puntero interno. No hay asignación, E/S ni ordenación por fotograma.

Release Win32 2/2 dirigido (`vcp_abi_gateway_tests` y regresión del coordinador), salida 0. Se verificaron versión/tamaño/capacidades, colas ampliadas sin sobrescritura, ambigüedad, duplicado, reentrada, hilo equivocado y conflicto persistente. El test retiró el proveedor antes de liberar la memoria de su objeto y luego recibió STALE desde la tabla residente sin acceder a esa memoria; también probó reemplazo por generación superior. Falta conectar DLL C y C++ separadas y probar alta parcial/reintento dinámicos.

## Checkpoint 3. Interoperabilidad binaria

Se cargaron dos DLL compiladas por separado, en C11 y C++. El host resolvió `VanillaPlus_QueryAbi` con `GetProcAddress` y verificó ambos órdenes de carga, la entrega por ID, el reinicio, la retirada previa a la descarga y el rechazo del token antiguo. Un fallo inyectado durante la compensación de un registro parcial dejó el callback inerte y bloqueó la retirada del proveedor hasta reintentar. CTest dirigido en MSVC x86 Release con `VCP_BUILD_ASI=OFF` dio **2/2**, código 0.

No se encontró otro compilador Win32 en PATH ni en las ubicaciones conocidas de Visual Studio o LLVM. La validación cruzada queda pendiente.

## Checkpoint 4. Validación completa en Win32

Código probado en checkout limpio: `52ec14bb2c7b5f2492c4fce0fcf95bbc18ec6dbe`. MSVC 19.44.35230, CMake con generador Visual Studio 2022 Win32, SDK 10.0.26100.0, `BUILD_TESTING=ON` y `VCP_BUILD_ASI=OFF`. Se compiló en serie y se confirmó que el árbol de compilación tenía cero ASI.

| Configuración | Pruebas registradas y aprobadas | Tiempo total CTest | Repeticiones extra del host ABI |
| --- | ---: | ---: | ---: |
| Release | 13/13 | 2,09 s | 5/5 |
| Debug | 13/13 | 1,08 s | 5/5 |

Compilación y CTest terminaron con código 0. Se conservaron las nueve pruebas anteriores y se añadieron `vcp_abi_layout_c`, `vcp_abi_layout_cpp`, `vcp_abi_gateway_tests` y `vcp_abi_host`. La regresión COMPAT-002 midió cuatro ventanas de 12 ciclos por configuración. Se observaron 71 handles en las ocho ventanas y un incremento entre comienzo y final de 8.192 bytes privados en Release y 4.096 en Debug. La muestra es local al host sintético. Las dos DLL nuevas se descargaron cooperativamente en ambos órdenes; sus repeticiones fueron procesos independientes.

`dumpbin` verificó los seis binarios siguientes como PE32 i386. Se comprobaron los nombres exactos de exportación y se registraron los SHA-256 de esta compilación local.

| Configuración | Binario aislado | Símbolos exportados | SHA-256 |
| --- | --- | --- | --- |
| Release | `vcp_abi_host.exe` | `VanillaPlus_QueryAbi` | `39DF34555957E6C44EF6991630E15132F5A54019AD999128C8B303A0BA95FB92` |
| Release | `vcp_abi_client_c.dll` | `AbiAttach, AbiDetach` | `0A6A448C913BB66FBC3F9F0CF2AC5FB8A13FBD88625CB1E20036E8D1FBC2247A` |
| Release | `vcp_abi_client_cpp.dll` | `AbiAttach, AbiDetach` | `63EDE8A43789B4994395E059D1AE70B66B96DD8B799D7B573E4E496CB8C4C50F` |
| Debug | `vcp_abi_host.exe` | `VanillaPlus_QueryAbi` | `0394C42D398B8791C766DA7C3609F5FB889F04ACEDEB74B8D0465A7FE9E39507` |
| Debug | `vcp_abi_client_c.dll` | `AbiAttach, AbiDetach` | `0ED444DDA95D41B3FFE020EC043E757CF4D61A457372B053947EADAB30ECC925` |
| Debug | `vcp_abi_client_cpp.dll` | `AbiAttach, AbiDetach` | `24993A73E0D769CA7454A8CB2823D04E18C4B82EBDE6D7386006C12886E3008B` |

El único fallo del flujo fue una comprobación del índice de Git por un espacio al final de una línea del checkpoint 3. Se corrigió antes de publicar. No hubo fallo del compilador, de CTest ni de la inspección binaria. El turno queda liberado.

## Contrato ABI v1.0

- Plataforma Win32 x86 little-endian, C11 o C++ y llamadas `__cdecl`. El punto de entrada es el símbolo sin decorar `VanillaPlus_QueryAbi`, resuelto en un módulo acordado que permanece cargado durante el proceso. Cada consumidor conserva una copia de la tabla. La tabla no guarda una dirección ni un contexto del proveedor desmontable.
- `query(major, min_minor, out, out_size)` exige la versión mayor exacta y una menor igual o superior a la solicitada. Un cambio incompatible requiere otro major. Una revisión menor preserva el prefijo, los offsets, las convenciones y la semántica anteriores. Las extensiones se añaden al final y solo se escriben si el búfer declarado las admite. El consumidor usa únicamente campos cubiertos por el tamaño devuelto y la versión negociada.
- `pack(8)` local. Tamaños en bytes de v1.0: tabla 28, descripción de proveedor 24, evento 24, token 16 y solicitud 32. Los tipos, offsets y firmas normativos están en `include/vcp/compat_abi.h`. Las entradas reservadas valen cero. Las solicitudes declaran al menos el prefijo completo de la versión que usan. Los buffers están alineados y accesibles por la longitud declarada. Las operaciones fallidas conservan las salidas y se mantienen intactos los bytes que siguen al prefijo escrito. La ABI presupone módulos cooperativos dentro del mismo proceso.
- `discover(required, optional)` exige un único proveedor activo. Devuelve generación, capacidades ofrecidas y capacidades solicitadas que se concedieron. Un bit requerido desconocido o ausente devuelve `UNSUPPORTED`. Los opcionales desconocidos se ignoran. Sin proveedor devuelve `ABSENT`; con varios devuelve `AMBIGUOUS` y se bloquean altas y despacho. El descubrimiento procede del registro del host acordado.
- Una suscripción registra un ID de consumidor no nulo, una fase admitida y un callback. El mismo ID en la misma fase y generación se rechaza con `DUPLICATE`. Los tokens son opacos por contrato, de tamaño fijo y ligados a la generación. Son identificadores locales al proceso. Las generaciones y seriales carecen de reutilización dentro de su ámbito. Una baja repetida o una generación retirada devuelve `STALE`. Añadir, retirar o reiniciar la infraestructura desde el callback se rechaza con `BUSY`; las operaciones de la tabla desde otro hilo devuelven `WRONG_THREAD`. La consulta del layout solo copia datos inmutables.
- Tick, mapa, minimapa y reinicio son fases separadas. Cada entrega ordena por ID mediante el broker existente, con el orden mantenido al dar de alta. El reinicio avanza la época; cada secuencia se comprueba dentro de su fase y época. El evento es de solo lectura y se presta durante el callback. El callback retorna normalmente, evita bloquear y no propaga excepciones por la frontera C. El despacho del fixture usa almacenamiento acotado y carece de asignación dinámica, ordenación y E/S por evento.
- El host habilita el registro antes de exponer la tabla y controla el hilo propietario y la descarga. El consumidor conserva su módulo y datos hasta confirmar todas las bajas. Si un alta parcial falla y la compensación queda ocupada, debe desactivar su lógica, conservar los tokens pendientes y reintentar antes de liberar el módulo. La retirada requiere cero suscripciones y elimina el único puntero interno antes de permitir que se destruya el proveedor. Una tabla copiada sigue siendo utilizable mientras exista el gateway residente. El contrato requiere retirada cooperativa.
- Los códigos de retorno son de 32 bits. `INVALID` indica parámetros o estado de entrada inválidos, `BUFFER_TOO_SMALL` un prefijo insuficiente, `VERSION` incompatibilidad ABI y `CAPACITY` falta de espacio. `CONFLICT` mantiene inerte la entrega si cambia la propiedad observada, con la baja cooperativa todavía disponible. `REJECTED` expresa rechazo interno de una operación que pasó la validación del gateway. Los códigos existentes conservan sus valores en revisiones menores.

El límite de esta validación es el host aislado. El fixture de referencia reutiliza el coordinador experimental y sus sitios sintéticos. Quedan pendientes la asignación compartida de IDs entre repositorios, la revisión independiente y la adopción por módulos productivos mediante un gateway residente acordado. La compatibilidad con otro compilador y con el loader real aún requiere pruebas.

## Checkpoint 5. Registro de CTest por prueba

Extracto de los logs de la matriz del checkpoint 4 para el código `52ec14bb2c7b5f2492c4fce0fcf95bbc18ec6dbe`. Los nombres salen del manifiesto CTest y los resultados y tiempos de los logs de cada configuración.

| Prueba | Release | Debug |
| --- | --- | --- |
| `vcp_core_tests` | Aprobada · 0.08 s | Aprobada · 0.05 s |
| `vcp_tick_tests` | Aprobada · 0.06 s | Aprobada · 0.05 s |
| `vcp_interop_host` | Aprobada · 0.79 s | Aprobada · 0.09 s |
| `vcp_compat_tests` | Aprobada · 0.02 s | Aprobada · 0.05 s |
| `vcp_compat_host` | Aprobada · 0.09 s | Aprobada · 0.09 s |
| `vcp_consumer_host` | Aprobada · 0.23 s | Aprobada · 0.27 s |
| `vcp_abi_layout_c` | Aprobada · 0.01 s | Aprobada · 0.06 s |
| `vcp_abi_layout_cpp` | Aprobada · 0.01 s | Aprobada · 0.05 s |
| `vcp_abi_gateway_tests` | Aprobada · 0.02 s | Aprobada · 0.06 s |
| `vcp_abi_host` | Aprobada · 0.02 s | Aprobada · 0.10 s |
| `vcp_boot_tests` | Aprobada · 0.34 s | Aprobada · 0.08 s |
| `vcp_patch_model_tests` | Aprobada · 0.06 s | Aprobada · 0.05 s |
| `vcp_parser_mutation_tests` | Aprobada · 0.33 s | Aprobada · 0.07 s |

En ambos logs el gateway confirmó negociación, límites, referencias caducadas y reintento. La prueba binaria confirmó intercambio cdecl, compensación, reinicio y descarga cooperativa para C → C++ y C++ → C. Los tiempos corresponden a esta ejecución local y se incluyen como evidencia de la matriz.
