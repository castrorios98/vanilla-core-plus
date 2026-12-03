# COMPAT-002 · Consumidores Vanilla Plus en un host aislado

## Checkpoint 0 · Alcance y reutilización

Base exacta `a80d2e7f618bffbaf944f36c5c3864fd0c077690`, rama `codex/compat-002-consumers`. Se revisaron POLICE-007, Hub #2, instrucciones/protocolo y los contratos de TickBroker y la ABI v3 de COMPAT-001. El HEAD de la rama anterior sólo añade documentación al commit probado. Se reutilizarán el coordinador, el catálogo de sitios, la reserva de propietario y los tokens; se ampliará la negociación de subconjuntos y se modelarán cinco consumidores de prueba sin portar código de juego. Conservar el comportamiento de los fixtures antiguos. No hay compilaciones ni pruebas nuevas en este checkpoint. Ningún ASI, hook ni acceso a GTA.

## Checkpoint 1 · Capacidades y adaptadores

El coordinador conserva el comportamiento predeterminado de COMPAT-001 y permite anunciar un subconjunto que valida también al suscribir/publicar. Se reutiliza la ABI v3 y la reserva sintética única de sitios. Los cinco perfiles compilan el mismo adaptador en DLL independientes. Traffic, Police y Car Owner requieren procesamiento y reinicio. Gas requiere esos dos sitios y puede añadir ambos dibujos. GPS requiere además minimapa, con mapa opcional. La política de mínimos es una decisión del fixture, no un requisito validado de los mods existentes.

El adaptador exige generación actual y capacidades mínimas, registra por perfil y conserva tokens de limpieza ante un fallo de baja. Tick produce sólo un estado temporal de prueba; restart lo limpia; el dibujo lo consume sin actualizar procesamiento. Win32 Release con ASI desactivado: compilación de las cinco DLL y CTest dirigido COMPAT-001/coordinador 2/2. Las cinco DLL todavía no se ejecutaron. Siguiente: host de integración y pruebas de reversión, capacidades y recursos.

## Checkpoint 2 · Host de integración Win32

El host carga cinco DLL distintas, en orden directo e inverso. Valida orden estable por dueño y cero duplicados en las trazas. Se probaron tres proveedores: todos los sitios, procesamiento/reinicio/minimapa y sólo procesamiento/reinicio. Gas degrada el dibujo opcional; GPS rechaza el último proveedor por falta de minimapa sin dejar suscripciones. Se rechazaron tabla nula, versión/tamaño incompatibles y una tabla válida de generación anterior tras sustituir el proveedor.

El fixture distingue callbacks de tick, mapa/minimapa y restart. Tras restart limpia el dato temporal, rechaza tick de época anterior y no dibuja el dato previo antes de recibir otro procesamiento. Se forzó un alta parcial por dueño ocupado y un fallo puntual en su rollback: el adaptador retuvo el token para limpiarlo, no notificó desde el alta incompleta y bloqueó cierre hasta la baja. Se reutilizó la carga y comprobación de desmapeo en ambos hosts. No se modifica la ABI de ningún ASI.

El primer build del host falló por C4389/C2220, comparación signed/unsigned en una aserción. Se tipó el esperado como uint32_t con /WX intacto. Win32 Release serial: CTest dirigido `vcp_consumer_host` y `vcp_compat_host` **2/2**, salida 0. Siguiente: ventanas repetidas de recursos y revalidación completa Release/Debug.

## Checkpoint 3 · Resunción y recursos del host

Se verifica que, después del reinicio, un nuevo tick crea un estado de la época actual y el dibujo vuelve a consumirlo. El host ejecuta un calentamiento de 12 ciclos y tres ventanas de 12 ciclos. Cada ciclo combina cinco DLL, órdenes alternos y proveedor con o sin mapa. Mide tiempo de pared, handles, memoria privada, working set y pico de compromiso tras retirar y desmapear todas las DLL. El criterio de handles se compara con la base calentada de ese proceso; se exigen bajas y desmapeos en cada ciclo. Las mediciones de memoria son observaciones, sin umbral artificial.

Win32 Release dirigido: host 1/1, salida 0. Handles 71/71/71/71, privada 1.052.672 bytes en las cuatro muestras. Siguiente: matriz completa Win32 Release y Debug contra el commit de código.

## Checkpoint 4 · Matriz Win32 y entrega

Código probado: `668051bd506ad3a612c0c9035189e2c43394e6f7`. MSVC 19.44.35230 x86, Visual Studio 17 2022, CMake/CTest 3.31.6-msvc6. Configuración `-A Win32 -DBUILD_TESTING=ON -DVCP_BUILD_ASI=OFF`. Build serial con `--parallel 1 -- /nodeReuse:false`; CTest `-C <config> --no-tests=error --verbose --output-on-failure`.

| Pruebas sobre el mismo SHA | Release | Debug |
|---|---:|---:|
| Nueve tests registrados del build sin ASI | 9/9 | 9/9 |
| `vcp_consumer_host` repetido con `--repeat until-fail:3` | 3/3 | 3/3 |

Todas las invocaciones salieron con código 0. En la matriz completa, el host nuevo ejecutó ambos órdenes, tres combinaciones de capacidades, rechazo de tabla ausente/incompatible/caducada, alta repetida y rollback con fallo inyectado, fases y reinicio con dibujo nuevo después de un tick nuevo. El escenario de reemplazo rechaza una tabla de la generación antigua y acepta la nueva. El host exige desmapeo de cada DLL tras baja y FreeLibrary. No se comparan ASI reales.

| Muestras tras 12 ciclos por ventana (una de calentamiento y tres medidas) | Release | Debug |
|---|---|---|
| Handles | 71 / 71 / 71 / 71 | 71 / 71 / 71 / 71 |
| Memoria privada, bytes | 1.048.576 / 1.056.768 / 1.056.768 / 1.056.768 | 1.064.960 en las cuatro |
| Working set, bytes | 5.570.560 / 5.578.752 / 5.578.752 / 5.578.752 | 5.808.128 en las cuatro |
| Pico de compromiso, bytes | 1.105.920 / 1.114.112 / 1.114.112 / 1.114.112 | 1.118.208 en las cuatro |
| Tiempo de pared por ventana, µs | 21.751–22.217 | 22.798–24.054 |

Los contadores describen el proceso completo sintético. La memoria privada Release creció 8 KiB en la primera ventana medida y después se estabilizó; esto no identifica el origen ni prueba ausencia general de fugas. No es un perfil de coste por frame o de GTA.

PE32 i386 verificado en todos los artefactos siguientes, con `ConsumerAttach`, `ConsumerDetach` y `ConsumerRead` como únicas exportaciones de cada DLL de prueba. No se produjo ningún ASI.

| Artefacto aislado | SHA-256 Release | SHA-256 Debug |
|---|---|---|
| vcp_consumer_host.exe | `49c62cd350f76857cb79121cb21630f84491debd6ba0c3de55b09110ec4bf91b` | `97e28ea000f6f41873cda675fd3745aac41d3aa168a18183eb965f94ec40d21c` |
| vcp_consumer_traffic.dll | `65fea0b7cf06b32e44f735c3733721cbb97c56a48cb6ffbc0122bdde41ebea22` | `5c4570d8b4687c6f4faf0d189289058ebb03dc17d07d44c94dbd6c70afd52eb0` |
| vcp_consumer_gas.dll | `2d2f9d723ab3d458753f4da31609d87fb712ddc5fd3ce82afe3bea80aef29256` | `879b5364621b870f616721ea66fbae21eaff5158cf535365f336fa1167c829f0` |
| vcp_consumer_gps.dll | `4e4aba6ce224955389cb79186fc51b5e02aacb51b94816987ab8b60c915603e4` | `fb6897e8e781399dcae5bcf2e18924be2ad7909001f2eaac631db741a7a6f3f8` |
| vcp_consumer_police.dll | `ee2eceac85bc70839c415c5afb04dae66fdab100ea850349852cbe146401b9dd` | `986a4a810dcb1d6b026d8a3c93081b427d05a95378a7c5b3e2c4320c3c57575a` |
| vcp_consumer_owner.dll | `180149c4a8ee159014f37510557fe3c8be38f76183b00c588db7696ba6a8a78b` | `2898cd69808996c39ea16cd333139b0e5dfe5eb710c4e255d968bd54a26b29ec` |

### Límites antes de una ABI pública

- La tabla v3 mantiene versión, tamaño, sitios y generación; los clientes originales que requieren todo siguen rechazando proveedores parciales. Los mínimos y opciones de estos perfiles son decisiones del fixture. Debe acordarse por sitio qué es obligatorio y qué degradación es válida para los mods reales, además de compatibilidad con extensiones, propietario y orden de dibujo.
- Hoy se compila todo con el mismo MSVC x86. Queda fijar convención, tamaños/alineación/offsets, transmisión por valor del token, layout por toolchain y reglas de extensiones/capacidades desconocidas. Verificar desde C y C++ independientes. El callback de traza y la ABI de snapshot pertenecen a las pruebas y deben salir de una interfaz pública.
- La expectativa de generación proviene del host de confianza. No se puede dereferenciar una tabla asociada a un módulo descargado ni autenticar proveedores porque un número coincida. Falta diseño de descubrimiento, unicidad por proceso, lifetime de tabla/contexto, invalidación antes de descarga, parada ordenada y códigos tipados para ausente, incompatible, caducado, busy o error de rollback. Este fixture exige llamadas seriales del hilo propietario; no prueba callbacks maliciosos, punteros inválidos, concurrencia de clientes ni unload forzado.
- El coordinador reserva y coteja matrices de bytes sintéticos; incluso un proveedor parcial mantiene esa reserva conservadora. No mide rango, ABI de retorno, propiedad o semántica de sites nativos. Los perfiles usan datos de prueba; no portan simulación, persistencia, control de peatones, rutas ni render de los mods reales. La convivencia de los ASI actuales, el coste en juego y la adopción de la ABI requieren adaptación, verificación por versión, auditoría independiente y autorización pre-GTA.

Turno liberado. Resultado verificado sólo en el host aislado Win32. No se ejecutaron Linux ni Actions, no se tocaron ASI instalados, no se activaron hooks, no se accedió a GTA ni se fusionaron ramas. **Pre-GTA no aprobado.**
