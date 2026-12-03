# COMPAT-010 · Verificación estática del candidato nativo

## Checkpoint 0. Alcance

Base exacta COMPAT-009 `235c3c6f7fab1bcf5f9a62a24ced4a4cc7a40938` y rama `codex/compat-010-native-verification` verificadas. Se consultaron AGENTS, WORKFLOW, TASKS, PROJECTS, el informe anterior y las puertas pre-GTA. La autorización actual limita el acceso a lectura de archivos instalados. Se localizó un directorio candidato por nombre, sin abrir aún el ejecutable. Se comprobará identidad PE, las llamadas y el reloj, y se distinguirá evidencia de disco y posibles conflictos entre módulos. No se publicarán rutas privadas o copias de binarios. Sin compilación, ejecución, cambios en el juego, instalación ni merge.

## Checkpoint 1. Identidad del archivo y comprobación inicial

Se localizó el ejecutable instalado en un directorio que contiene el juego, sus cargadores y mods. El directorio homónimo de Program Files contiene un instalador y no se usó como candidato. El candidato `gta_sa.exe` mide **14.383.616 bytes** y su SHA-256 es `1DE2CD9805DDFF5E2ED76D1F36414CFFFCF3684AAE3DDCE703C5235096B347FA`. GNU objdump lo identificó como PE32/i386, base `0x00400000`, entrada `0x00824570`, sin directorio de firma y con secciones adicionales, incluida `.HOODLUM`. Windows no devolvió metadatos FileVersion/ProductVersion. La copia `gta_sa.exe.Backup` tiene igual tamaño y SHA-256 distinto `F01A00CE950FA40CA1ED59DF0E789848C6EDCF6405456274965885D0929343AC`. El nombre de la copia no acredita que sea una referencia limpia.

La primera lectura de instrucciones confirmó las llamadas directas en disco en el sitio de proceso `0x53E981 → 0x53BEE0` y reinicio `0x53C6DB → 0x53BCF0`. La secuencia también mostró la segunda llamada de reinicialización tras fallo de carga, en `0x53C76D`. Pendiente clasificar la variante exacta según la firma del SDK, contrastar el timer y la cobertura y auditar módulos. No se ejecutó ni cargó el ejecutable.

## Checkpoint 2. Variante, bytes y cobertura del reinicio

La firma leída en `0x401000` es `E9 7B 19 16 01`. Su DWORD inicial `0x16197BE9` corresponde a **1.0 US HoodLum (1002)** en el detector fijado. Compact usa una firma distinta. La metainformación de COMPAT-009 lista referencias Compact, pero los eventos del SDK usan `AddressList`, que para GTASA genera las mismas entradas para 1001 y 1002. Para este candidato se comprobaron los bytes del disco de forma independiente. No se certifica una distribución original a partir de esa firma. [Detección del SDK](https://github.com/juicermv/plugin-sdk/blob/3aee1bfbfac78252cd4e64da59a6a811a2b9ada1/shared/GameVersion.cpp#L13-L33) · [Expansión por versión](https://github.com/juicermv/plugin-sdk/blob/3aee1bfbfac78252cd4e64da59a6a811a2b9ada1/shared/RefList.h).

Comparación binaria completa con `.Backup`: tres bytes distintos en offsets `0xD8–0xDA`, todos en el DWORD PE `CheckSum` (`0x00DBD6A9` instalado y `0x00DC5BEA` copia). El contenido restante coincide. Esto explica los dos SHA-256 distintos; la copia local no es evidencia independiente de procedencia.

| Sitio en disco | Bytes | Interpretación |
| --- | --- | --- |
| `0x53E968` | `E8 A3 31 02 00` | Llama a `CTimer::Update` en `0x561B10`, antes de proceso. |
| `0x53E981` | `E8 5A D5 FF FF` | Llama a `CGame::Process` en `0x53BEE0`. Sitio de SDK `gameProcessEvent` AFTER. |
| `0x53C6DB` | `E8 10 F6 FF FF` | Primera `ReInitGameObjectVariables`, `0x53BCF0`. Único sitio de `restartGameEvent`. |
| `0x53C70B` | `E8 A0 50 09 00` | Llama a `GenericLoad` en `0x5D17B0`, después del aviso. |
| `0x53C76D` | `E8 7E F5 FF FF` | Segunda reinicialización en el bloque de fallo de carga. El evento SDK no cubre esta llamada. |
| `0x561814` / `0x561C5D` / `0x561C66` | `A3` / `A1` / `A3` con operando `4C CB B7 00` | Inicialización a cero, lectura y escritura del contador. `INC EAX` en `0x561C65`. |
| `0x5D1FD4` | `89 0D 4C CB B7 00` | Restaura el contador desde el bloque de variables de la partida. |

`0x00B7CB4C` cae en la parte virtual sin bytes de disco de `.data`, con permisos R/W. Se verificó su almacenamiento a partir de las instrucciones que lo usan. En `Update` las ramas de pausa confluyen antes del incremento. La salida temprana si falta el timer evita esa escritura. `FrontendIdle` también llama al timer. Los dos recorridos del bucle principal comprobados, carga y reinicio posterior al primer juego, llaman a `InitialiseWhenRestarting`. En el fallo, la segunda llamada sigue a la primera ya notificada, dentro de la misma función, y no justifica activar otra época ni instalar otro hook. Se confirma el diseño de invalidar con el primer aviso y esperar al postproceso válido. La entrega efectiva del aviso con la cadena de módulos, arranque inicial y variantes de terceros requieren evidencia posterior. [Semántica de eventos](https://github.com/juicermv/plugin-sdk/blob/3aee1bfbfac78252cd4e64da59a6a811a2b9ada1/shared/Events.cpp) · [Control de flujo reconstruido](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Game.cpp#L673-L728).

Resultado del análisis en disco. Ninguno de esos sitios de llamada aparece redirigido en el archivo. Eso no determina sus bytes en memoria tras cargar los módulos.

## Checkpoint 3. Modificaciones instaladas y solapamientos

Se inventariaron 36 PE i386 en el directorio raíz y en scripts, modloader y CLEO (13 ASI, 19 DLL y 4 módulos CLEO). Se cribaron sus secciones de código y datos para diez direcciones de proceso, reinicio, carga y reloj, y se contrastaron los positivos relevantes con desensamblado. También se buscaron los mismos literales en 183 scripts compilados. No hubo coincidencias literales en los scripts; la criba no interpreta instrucciones CLEO ni cubre direcciones calculadas, firmas, redirecciones dependientes de configuración o módulos externos. La configuración de Mod Loader no desactiva globalmente sus mods. El inventario acredita presencia en disco, no que cada módulo esté activo.

| Sitio o dependencia | Evidencia en el archivo instalado | Riesgo |
| --- | --- | --- |
| Proceso `0x53E981` | Traffic AI, GPS y Gas Station preparan ese sitio en código de registro. Traffic tiene SHA-256 `524B4C88EF3676F9556086225EDED0DE98055307516DD017D786270AE774A4DB`, idéntico a TRAFFIC-018 documentado. CLEO 4.4.4 selecciona desde su tabla el sitio y la función original y pasa el sitio a una rutina de registro. | Solapamiento estático. El orden de cadenas y la cantidad de invocaciones efectivas quedan pendientes. |
| Primer reinicio `0x53C6DB` | GPS y Gas Station incorporan ese sitio a sus registros. CLEO+ carga la dirección y la traduce, además de leer el contador. | Competencia plausible por el primer aviso. Desensamblar referencias no acredita activación o propiedad efectiva. |
| Ambos reinicios `0x53C6DB`, `0x53C76D` | **SilentPatchSA 1.1.34.1** pasa ambos sitios a una rutina que lee y conserva cada destino anterior, escribe los dos desplazamientos relativos y encadena ambos destinos desde sus wrappers. SHA-256 `908E1D12E36BA809A8CE584BE0BD29239349968259A5DE593F9B0CC71DBB352B`. | **Colisión directa de rango demostrada en el código del módulo**, condicionada a ejecutar esa ruta. Se desconoce su orden efectivo con otros wrappers. El segundo sitio no debe añadirse al adaptador para compensar cobertura. |
| Funciones vecinas | Framerate Vigilante y MixSets referencian entradas de Process, Restart y ReInit, sin evidencia de escritura de los dos call sites del adaptador mediante esta criba. | Riesgo indirecto pendiente. Los negativos por literal no descartan hooks. |
| Cargador | PE del juego importa `vorbisFile.dll`. La copia instalada contiene `*.asi`, referencia `vorbisHooked` e importa enumeración, carga de DLL y protección de memoria. Mod Loader también importa carga dinámica. | Proxy compatible con un mecanismo de carga ASI. Identidad/versionado exactos y orden efectivo no demostrados. No se equipara al Ultimate ASI Loader validado en host anteriormente. |

También se verificaron llamadas originales en disco para `initGameEvent` (`0x748CFB → 0x53E580`), `initPoolsEvent` (`0x5BF85B → 0x550F10`) y `shutdownPoolsEvent` (`0x53CA5C → 0x5519F0`). No se trata a los eventos de pool como sustitutos de la frontera del reinicio en WinMain. El callback existente de Traffic es el candidato a único punto postproceso. Cualquier entrega de reinicio exige conservar la cadena de terceros y un titular explícito.

## Checkpoint 4. Puerta pre-GTA y cierre

Se repitió la lectura SHA-256. El ejecutable instalado, su copia local y los 36 módulos PE conservaron sus hashes. El diff contra COMPAT-009 sólo añade este informe. No se ejecutó GTA, no se cargaron módulos, no se compiló ni se reservaron recursos de compilación. Sin cambios en los archivos del juego, instalaciones, D4 o merge.

| Módulo relevante | SHA-256 verificado al cierre |
| --- | --- |
| `CLEO.asi` | `748EA0B36A1580652146C8B443066BDD81EF14556431805B2102F0F1F44CAA08` |
| `modloader.asi` | `64924C98BDD76B480DB2A71A3CDA7297620E78307F2CF3B9FE433D80807FAA26` |
| `SilentPatchSA.asi` | `908E1D12E36BA809A8CE584BE0BD29239349968259A5DE593F9B0CC71DBB352B` |
| `vorbisFile.dll` | `C33E1BAFAFD441B42EAA6D322393B9DD700F8A9C13FB2E7780DAF49707A46353` |
| `SA.GPS.REDUX.asi` | `0CDFDBC6C08235C57593E01D386E3B32F42036E58937F1C151DBF52B098988F4` |
| `VanillaGasStation.asi` | `8D70DC8261672068CF8D8F14091E901A590C30ACA7CC7B8D3D415AE9D77410C3` |
| `VanillaTrafficAI.asi` | `524B4C88EF3676F9556086225EDED0DE98055307516DD017D786270AE774A4DB` |
| `CLEO+.cleo` | `FF4D164F13F2C6BE32D28C93C713EE4C7EE44065FE70EC972CF0B483CF5F642D` |

**Veredicto.** Verificación estática completada para el SHA indicado. Adopción nativa bloqueada. Los sitios y el reloj son coherentes con el candidato 1.0 US HoodLum en disco. SilentPatch y los mods que declaran los mismos sitios impiden tratar esos bytes como evidencia de propiedad exclusiva en memoria.

1. **Integración y seguridad de sitios pendientes.** Fijar explícitamente variante, SHA, identidad del cargador y contrato por sitio en el candidato. Reutilizar el callback de Traffic para el postproceso con un único titular. Acordar una fuente de reinicio que preserve la cadena instalada, cubra carga/reinicio sin duplicar la época y suspenda el adaptador ante ausencia o ambigüedad. Conservar al segundo reinit dentro de la transición ya abierta. Validar exactitud de bytes, propietario, frontera del mundo y rechazo seguro en presencia de desvíos. Mantener D3 como diagnóstico existente y D4 inactivo.
2. **Pruebas del candidato exacto pendientes.** COMPAT-009 conserva evidencia de reloj en host. Falta candidato nativo revisable y su matriz portable/Win32 x86 Release y Debug con loader identificado fuera del juego. Reproducir desvío previo, orden y titularidad en fixture con terceros representados, carga fallida, reinit adicional, pool ausente, reversión y retirada cooperativa. Identificar PE, dependencias, exportaciones y SHA-256 del artefacto exacto. La seguridad de parches se evalúa con host/buffers si algún candidato pretende escribir bytes.
3. **Auditoría y autorización pendientes.** Revisar independientemente el SHA del futuro candidato junto con su configuración, riesgos de otras dependencias, recursos y retirada. Mantener la prueba GTA bloqueada hasta evaluación y autorización explícitas. Una primera prueba autorizada sería pasiva, en copia y con respaldo, con observación de orden efectivo, arranque, pausa, carga correcta/fallida y coexistencia. La inspección de disco no establece ese orden ni prueba rendimiento o compatibilidad con todos los mods.

Evidencia limitada al conjunto de archivos inspeccionados y sus lecturas a fecha de la sesión. Sin resultado dinámico nuevo.
