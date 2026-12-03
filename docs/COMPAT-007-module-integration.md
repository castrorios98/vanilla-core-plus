# COMPAT-007 · Piloto de integración de módulos

## Checkpoint 0. Inicio

Base exacta COMPAT-006 `058cf45b3b3baf4f1fd735e56798af684e1d86c6` y rama `codex/compat-007-module-integration` verificadas. Se leyeron AGENTS, WORKFLOW, TASKS, PROJECTS y el protocolo pre-GTA. Alcance de escritura: fixtures de Core y coordinación del Hub. Traffic AI, GPS Plus y Gas Station se consultan en solo lectura. Se revisarán primero código nativo y portabilidad de sus fuentes, y se aislarán las incompatibilidades. El turno figura libre y se reservará antes de compilar. Sin ejecuciones nuevas, GTA, ASI, hooks ni merge.

## Checkpoint 1. Código real y límites de integración

| Módulo y SHA consultado | Punto portable para el piloto | Conflictos y límites de adopción |
| --- | --- | --- |
| [Traffic AI](https://github.com/castrorios98/trafico-ia/tree/a97160a6a73595e4d0c4ab8f8ffdea25aaf2cc8b) | `src/core/geometric_candidate.hpp`, usado por el análisis geométrico D3, con posiciones sintéticas por valor. Tick y reinicio. | `src/diagnostic/passive.cpp` ya registra `sample` en `gameProcessEvent`, recorre el pool y escribe por ventanas de 300 callbacks. No se vuelve a registrar ni se llama al sampler o al escritor. La geometría no prueba líder ni pertenencia a carril. D4 queda fuera. |
| [GPS Plus U10](https://github.com/castrorios98/gps-vanilla-plus/tree/3002e0527228bb2e840fd099cc2ca30c42826c11) | `GPS_Vanilla_Plus_U8/src/util/LineGeometry.h`, funciones reales de recorte rectangular del mapa y circular del minimapa. Tick publica una muestra de ruta, dibujo la consume, reinicio invalida la muestra. | `GPS::Run` comprueba 1.0 US, modifica tablas de pathfinding y registra proceso, reinicio y dos eventos de radar. `DrawRadarOverlayHandle` puede invocar `GameEventHandle(true)` en mapa de pausa. El piloto excluye parches, búsquedas reales, streaming y RenderWare. Una migración futura requiere preservar el reloj de mapa en pausa y separar el texto HUD de la geometría. |
| [Gas Station](https://github.com/castrorios98/vanilla-gas-station/tree/d0611f72c63e12d17c1a6794efc2f3b5db822552) | `consumeAdaptive` de `src/AdaptiveFuel.h` con estado de prueba por valor, perfil preparado fuera del tick. Tick y reinicio. Los tres headers de esta cadena coinciden por blob con B2 `084418a1da8ebbe282b83df75e2378568a068668`. | `process` comparte el evento de juego y actualiza el tanque nativo. El módulo tiene reset de sesión en reinicio/pools, overlay de estaciones, fases scripts y ped, persistencia y hook de bicicleta. No trasladar esas fases al tick genérico ni tomar autoridad de combustible. La rama separada `0d3049b` ofrece observación experimental. Advierte que `vehicleTank()` puede insertar un tanque. No se invoca esa API. |

Los tres coinciden en procesamiento. GPS y Gas coinciden en overlay y reinicio. Repetir una operación vía Core y por el callback nativo duplicaría análisis, mantenimiento de rutas, consumo o reset. La migración exige escoger una sola ruta por responsabilidad fuera del despacho. El piloto reutilizará la ABI y el coordinador de Core. La ruta autónoma será una entrada explícita del host de prueba, con el mismo código portable, y nunca instala un fallback nativo. Se mantendrá el radar circular y no se inferirá rendimiento a 30 FPS.

Los repositorios se consultaron por el conector. Git directo sin credenciales rechazó el acceso a GPS y Gas. Se usarán únicamente cabeceras remotas verificadas y materializadas localmente en una carpeta de trabajo excluida del commit. El piloto será opt-in, con verificación de integridad y sin SDK, ASI, activos privados ni descarga automática. Revisión estática, sin ejecución aún.

## Checkpoint 2. Implementación y reserva

El ejecutable de prueba enlaza el fixture de Core. Un solo adaptador de suscripción ABI 1.1 gestiona la identidad Core, máscaras, retirada cooperativa y exclusión de la entrega autónoma mientras esté conectado o retenga bajas pendientes. Cada módulo usa su ID del catálogo. Traffic y Gas solicitan tick/reinicio. GPS solicita además ambos dibujos, toma una muestra propia en tick y le aplica los recortes originales en dibujo. Tras reset no hay recorte hasta disponer de otra muestra. El trayecto de Gas usa un valor inicial local y calcula una predicción, sin modificar un tanque. Las entradas sintéticas se reservan para posiciones, combustible y pantalla. Las tres operaciones evaluadas son código de los módulos.

El piloto es opt-in. Poner los cinco archivos de los SHAs del checkpoint 1 bajo un directorio local con las rutas de esta tabla. Pueden recuperarse mediante el conector autorizado o copiarse de checkouts propios. Pasar ese directorio como `-DVCP_MODULE_PILOT_ROOT=<directorio>` junto con `-A Win32 -DBUILD_TESTING=ON -DVCP_BUILD_ASI=OFF`. Construir el target `vcp_module_integration_host`, luego seleccionar su nombre en CTest. La configuración verifica SHA-256, normalizando CRLF a LF. La materialización local se verificó también por los cinco hashes de blob exactos de Git. Los archivos de origen quedan fuera de Core y no se descargan durante el build.

| Archivo relativo al directorio de insumos | Blob de Git | SHA-256 LF |
| --- | --- | --- |
| `traffic/src/core/geometric_candidate.hpp` | `c251a97f7ea209c02fde34941e7780074cd7157a` | `db0fa09eb64f67ca10059a054135134d65a2e24ca9e18c1cc04c9f905f8f3720` |
| `gps/GPS_Vanilla_Plus_U8/src/util/LineGeometry.h` | `70c0ec734683fd2b67a20ebb5bbf25e3d49799bc` | `bda587ab81c8aa79ef31e667ae35b310e81d11d1bcc21b422e5d7597a7d83c81` |
| `gas/src/AdaptiveFuel.h` | `2bbfbccd89666681edb77d7f692bd1fd37145364` | `f16bc58828ca895fda21713e0b6be67720b83679409b14b93c9aa9d63d5c2c54` |
| `gas/src/FuelCore.h` | `d6359363ca2817362e3123ce4c18440a8ab20f5a` | `5f902832793b6d8f805bf99f15c8170d742ecb191f9453abd85f7ce861ec225a` |
| `gas/src/FuelEngine.h` | `f55483339c96a31a1eb97ce82c5fe276cf1f229d` | `09da8e937b68e94cdef67d781cd41df3c9a08a7866e3cb51a9cb87d5b2863186` |

Se revisó el alcance del diff. Se reservó un job para validar Release y Debug, ejecutando sólo este piloto y controles de configuración. Todavía no se ha ejecutado CTest.

## Checkpoint 3. Resultados del piloto

Código probado en checkout limpio `28085153e305b5a6b05cdf257fd32b57be60a386`. MSVC 19.44.35230.0, SDK 10.0.26100.0 y CMake 3.31.6-msvc6. Win32 Release y Debug, un job y `VCP_BUILD_ASI=OFF`. Sin ruta de insumos, CTest registró exactamente las 15 pruebas anteriores. Con la ruta verificada registró esas mismas 15 más el piloto. Se compiló exclusivamente `vcp_module_integration_host` y se ejecutó `ctest -C <config> -R "^vcp_module_integration_host$" --no-tests=error --verbose --output-on-failure`. Resultado **1/1 Release (0,08 s) y 1/1 Debug (0,06 s)**, ambos código 0. Las 15 regresiones de COMPAT-006 permanecen registradas. No se volvieron a ejecutar.

| Escenario verificado en ambas configuraciones | Traffic AI | GPS Plus | Gas Station |
| --- | --- | --- | --- |
| Core ausente | Autónomo | Autónomo | Autónomo |
| ABI antigua incompatible | Autónomo | Autónomo | Autónomo |
| Core sin reinicio | Autónomo | Autónomo | Autónomo |
| Core con tick/reinicio y sin radar | Core | Autónomo | Core |
| Core con todas las capacidades | Core | Core | Core |

Todos pasaron reinicio y recuperación. El reinicio limpió resultados de Traffic y Gas y retiró la ruta y su geometría de GPS hasta el tick siguiente. Se verificaron valores de salida de los tres kernels, incluida la intersección del segmento con el radar circular. En cada escenario y configuración hubo 600 iteraciones de tick, mapa y minimapa tras reiniciar. Los contadores confirmaron una ejecución de cada cálculo por fase aplicable y que la invocación paralela de la entrada autónoma queda suprimida para los conectados. Cada ventana observó **0 asignaciones vía operadores C++** (sonda positiva de control ejecutada) y **0 cambios en contadores de operaciones y bytes leídos/escritos del proceso**. La revisión de las llamadas seleccionadas no encontró E/S ni asignación directa por C. Los contadores se limitan al ejercicio del host y no son una medición de costo nativo ni una certificación a 30 FPS.

| Configuración | Host verificado | SHA-256 local |
| --- | --- | --- |
| Release | PE32/i386 | `8983E9C742BDF8534424237492D874EE8B62F48CBEE3F0108EDFD29A564233D8` |
| Debug | PE32/i386 | `26534970743EE6DB0459D91B787CCA9A3731F4050171DDDC177371F180F7F47E` |

Cero ASI en la carpeta de build. Turno liberado. El piloto verifica el contrato del coordinador con código portable exacto e inyecta datos por valor. Quedan pendientes la propiedad de los callbacks nativos y sus dependencias de orden, la actualización GPS en mapa de pausa, el ciclo de sesión real de cada módulo y las puertas pre-GTA. No se publicaron fuentes de los tres módulos ni se modificaron sus repositorios.
