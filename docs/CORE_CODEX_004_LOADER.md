# CORE-CODEX-004 · Validación del ASI Loader

## Checkpoint 1 · Reserva, procedencia inicial y turno

2 de diciembre de 2026 (Costa Rica). Base de Core: `99bc376ec7ab151c21a8b80abed0af9a23f1a303`. Rama independiente: `codex/core-003-loader-validation`. Responsable: Codex Desktop. Seguimiento: [CORE-003 #8](https://github.com/castrorios98/vanilla-core-plus/issues/8).

Revisados WORKFLOW, AGENTS, PROJECTS y TASKS del Hub, las instrucciones en el candidato y en main y el [protocolo pre-GTA](https://github.com/castrorios98/vanilla-core-plus/blob/main/docs/PROTOCOLO_VALIDACION_PRE_GTA.md). La comparación de GitHub confirma que los dos commits posteriores en la rama de endurecimiento solo cambian su informe. Se volvió a calcular el SHA-256 local de los ASI Release y Debug y ambos coinciden con CORE-CODEX-003. Los binarios están disponibles para una prueba futura sin recompilar Core.

La cola actual asigna el siguiente turno pesado a GitHub Copilot CLI para TRAFFIC-CLI-018. No consta liberación. La ausencia de compiladores en el sondeo local no equivale a una liberación. El alcance actual es análisis y preparación sin compilar. Próximo paso: contrastar la publicación oficial Win32 de Ultimate ASI Loader v10.1.0, sus opciones y un modo reproducible para el host sintético. Ninguna ejecución del loader. Estado pre-GTA: **no aprobado**.

## Checkpoint 2 · Publicación oficial y contrato de alto nivel

La [publicación de ThirteenAG](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/tag/v10.1.0) identifica Ultimate ASI Loader v10.1.0 y lista `dinput8.dll` para Win32. `git ls-remote` con verificación TLS activa resolvió el tag a `3444a8a9be09f1d7da2a215e5619849007bac18c`. En los [activos publicados](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/expanded_assets/v10.1.0), el paquete Win32 `Ultimate-ASI-Loader-NoPDB.zip` declara SHA-256 `260cc5da8486c4857081bc311b87c582e811887d4da4090d2bf789cada7e54f5`. Se verificó la metadata; todavía no se compararon bytes descargados. La consulta directa a la REST API con curl de Windows falló por Schannel (`SEC_E_NO_CREDENTIALS`, código 35); la página oficial sí permitió verificar el digest.

El [código fijado de plugins](https://github.com/ThirteenAG/Ultimate-ASI-Loader/blob/3444a8a9be09f1d7da2a215e5619849007bac18c/source/loader/plugins/plugins.cpp#L43) carga cada ASI y resuelve `InitializeASI` después de que retorne LoadLibraryW, con deduplicación por módulo. Eso demuestra el orden nominal en fuente, no el contexto de todos los caminos de arranque. [El loader se fija al proceso](https://github.com/ThirteenAG/Ultimate-ASI-Loader/blob/3444a8a9be09f1d7da2a215e5619849007bac18c/source/loader/startup/startup.cpp#L661); la prueba debe usar procesos frescos y observar la salida, evitando una descarga en caliente forzada. Siguiente: identificar la licencia y la ruta de arranque soportada y preparar los controles del host. Aún sin compilación o ejecución del loader.

## Checkpoint 3 · Host y controles preparados

Se leyó el upstream exacto en un checkout de revisión. Su [licencia en el tag](https://github.com/ThirteenAG/Ultimate-ASI-Loader/blob/3444a8a9be09f1d7da2a215e5619849007bac18c/license) es MIT. [Las pruebas upstream](https://github.com/ThirteenAG/Ultimate-ASI-Loader/blob/3444a8a9be09f1d7da2a215e5619849007bac18c/tests/runner/tests_loading.cpp#L559) ejercitan `dinput8.dll` cargado dinámicamente por un host y un disparo con `Sleep`. Se prepararon [el host Win32 independiente](../tests/external_loader/isolated_host.cpp) y [su configuración](../tests/external_loader/dinput8.ini), sin asociarlos al ASI ni a su CMake distribuible. Las copias aisladas de los ASI Release y Debug conservan los hashes de CORE-CODEX-003. El host todavía no se compiló.

Modo previsto: `DontLoadFromDllMain=1`, `LoadFromAPI=Sleep`, `DebugLog=1`, búsqueda no recursiva en carpeta de plugins, ninguna capa de archivos de sustitución, sin volcados ni recarga C++. El [filtro del arranque](https://github.com/ThirteenAG/Ultimate-ASI-Loader/blob/3444a8a9be09f1d7da2a215e5619849007bac18c/source/loader/startup/startup.cpp#L118) rechaza llamadas con loader lock y exige la función configurada desde el ejecutable; se verificará dinámicamente con el log. UAL instrumenta las importaciones del **host sintético** como parte de su arranque normal; Core permanece pasivo, sin parches activos. El host no llama `InitializeASI`.

### Secuencia de la prueba posterior al turno

1. Adquirir exclusivamente el ZIP oficial Win32 NoPDB del tag fijado. Cotejar SHA-256 publicado antes de extraer; extraer solo `dinput8.dll` a la carpeta de trabajo. Registrar versión interna/Authenticode si está disponible, PE32 i386, hash de DLL, dependencias y export de identidad. Cualquier discrepancia bloquea la ejecución. El digest de la publicación vincula los bytes a esa distribución; no demuestra por sí solo una compilación reproducible desde el tag.
2. Compilar únicamente el host con MSVC x86, C++17, `/W4 /WX /permissive- /EHsc /MD /O2`, usando `include` del checkout. Verificar que es PE32 i386 e importa `Sleep`. Usar carpetas vacías e independientes por escenario, con el EXE y el proxy local, su INI al lado y solo el ASI verificado en `scripts`; pasar rutas Win32 absolutas normalizadas. Nunca reutilizar directorios, nombres, datos o binarios de GTA.
3. Ejecutar primero el control negativo, conservando el ASI en `scripts` y cambiando solo `LoadPlugins=0`, con salida esperada 0 y ausencia del módulo. Después activar únicamente el descubrimiento del ASI con `LoadPlugins=1`. Antes del disparo el módulo debe estar ausente; tras el disparo deben coincidir ruta y exportaciones, aparecer `UnrecognizedBuild` y un diagnóstico acotado, y ambos deben permanecer iguales después de otro disparo. Verificar también que el log del cargador muestra un arranque por `Sleep`, carga en ruta prevista y ausencia de loader lock en ese paso. Un segundo resultado terminal idéntico confirma estabilidad observada, no cuenta invocaciones internas.
4. Repetir con procesos frescos y tiempo límite por proceso. Capturar salida, código, tiempo, handles, memoria privada, working set y pico de compromiso antes de cargar, tras armar, tras el disparo y tras repetirlo. Contrastar con el negativo y registrar cualquier cambio inesperado de archivos. Como UAL se fija al proceso, comprobar salida normal y no forzar descarga en caliente. Esto no acredita compatibilidad con otros proxies, plugins reales, rendimiento de GTA ni ausencia general de fugas.

Turno pesado TRAFFIC-CLI-018 aún sin liberación en TASKS. El contrato anterior se revisó en fuente, y la evidencia local por ahora es de hashes y preparación. Ejecución dinámica, recursos y compatibilidad del loader con el ASI siguen pendientes. No se compiló ni se ejecutó el loader o el host. Pre-GTA: **no aprobado**.

## Checkpoint 4 · DLL y escenarios verificados sin ejecución

Se descargó el ZIP oficial Win32 NoPDB por HTTPS con OpenSSL, verificación de nombre y certificados activa y redirects limitados a GitHub y sus hosts de activos. La respuesta de curl/Schannel (35) y el EACCES del runtime Node se conservaron como fallos de transporte; no se modificó el control de seguridad. Tamaño del ZIP: 1.105.879 bytes. SHA-256 confirmado contra el digest de la publicación: `260cc5da8486c4857081bc311b87c582e811887d4da4090d2bf789cada7e54f5`.

Se extrajo solo `dinput8.dll`, sin cargarla. Su SHA-256 es `8ad504e4047ade8e7cd2915930b995830d944e3d4b5e80a70d630cfc990e2d4d`. El recurso interno indica `FileVersion=10.1.0` y `ProductVersion=10.1.0.0-3444a8a`. Dumpbin confirmó PE32 i386, `IsUltimateASILoader` y `DirectInput8Create`. Dependencias directas observadas: USER32, KERNEL32, GDI32, ADVAPI32, SHELL32, ole32, WS2_32 y d3d9; se comprobó disponibilidad local de d3d9 y dinput8 de Windows en SysWOW64. La firma contiene `CN=FusionFix` (huella `BBF3BE4F4890FD4E887C6DC3A91DC95ABDFBCC19`), pero Windows devuelve `UnknownError` porque la raíz de la cadena no es compatible con su proveedor de confianza. **No se verificó confianza Authenticode**; se conservó la configuración del sistema. La procedencia de estos bytes se contrastó con el ZIP y digest oficiales.

Se prepararon los directorios aislados `fixtures/disabled` y `fixtures/enabled` con el mismo proxy verificado y una sola copia de Core Release (SHA-256 `b223a0c109cd7232660f445fdd27f2e82e939e4027bbc68fb4f456c1fb386a13`), diferenciados solo por `LoadPlugins`. No contienen un ejecutable preparado para lanzar. Ningún binario de terceros se subió al proyecto.

Bloqueo actual: TASKS registra TRAFFIC-CLI-018 **en curso con el turno local reservado**. Pendientes tras su liberación: compilar solo el host, ejecutar primero el negativo y luego el positivo y verificar el log, el estado inerte, recursos y salida. No se ejecutaron el loader, el host ni GTA, ni se hicieron compilaciones. **NO APROBADO PARA INSTALAR EN GTA.**

## Checkpoint 5 · Reanudación y reserva

El propietario confirmó la finalización de TRAFFIC-CLI-018 y el Hub registra el turno liberado. El checkout y la rama remota coincidían con `35a91c9b4613d2c614490b890643eb98a8117be2`; se retomaron los escenarios existentes. Se verificó de nuevo el SHA-256 del ZIP y de ambas copias de la DLL y del ASI Release. No se detectaron procesos de compilación en el sondeo local. Se reserva el turno para el host aislado; no se recompilarán Core ni UAL. Siguiente: compilar el host en Win32, comprobar su identidad y ejecutar primero el control negativo.

## Checkpoint 6 · Host Win32 compilado

Se compiló únicamente `tests/external_loader/isolated_host.cpp`, con MSVC x86 de Visual Studio 2022 Build Tools, `/std:c++17 /W4 /WX /permissive- /EHsc /MD /O2 /DNDEBUG`. Compilación y enlace: salida 0. Dumpbin confirmó PE32 i386 y la importación de `Sleep`. SHA-256 del host aislado: `6d7817a3424ab546f21e7f00d99d7745e8a26da9283cdebbc5289c5069414e90`. Se conservan los binarios de UAL y Core del checkpoint anterior. Aún no se ejecutaron los controles.

## Checkpoint 7 · Control negativo ejecutado

`LoadPlugins=0`, con el ASI Release físicamente presente en `scripts`. Tres procesos Win32 nuevos: **3/3 salidas 0**, sin stderr ni timeout (210, 86 y 72 ms incluyendo arranque/salida). En cada run el host comprobó que Core no estaba mapeado antes ni después de `Sleep`. El log de UAL identificó `10.1.0 (3444a8a), Win32`, el disparo único en `.text`, la salida de la fase de carga y ningún arranque reportado bajo loader lock ni carga de Core.

Handles antes de cargar: 67–68; después de armar: 138–140; tras disparar: 139–141. Memoria privada tras disparar: 2.973.696–3.006.464 bytes. Los hashes del host, loader, ASI e INI quedaron iguales en cada ejecución. El único archivo generado fue el log previsto del loader. Siguiente: repetir con `LoadPlugins=1`.

## Checkpoint 8 · Positivo inicial y hallazgo del entorno

Con `LoadPlugins=1` los tres procesos salieron con código 0, sin stderr ni timeout (89, 87 y 87 ms). Cada run detectó Core ausente antes del disparo y cargado después desde `scripts`, con las tres exportaciones. El host nunca llamó `InitializeASI`. El estado fue `UnrecognizedBuild` y el diagnóstico acotado quedó idéntico tras repetir `Sleep`. Los tres logs registraron un disparo y una carga de Core, sin arranque bajo loader lock. No cambiaron los hashes de entrada.

El log reveló en los tres positivos un intento adicional de UAL de abrir `modloader\\modloader.asi` (error Win32 126); no se cargó. El entorno de prueba aún heredaba un extra del loader aunque no tenía ese plugin. La comparación de recursos inicial no se toma como el contraste limpio. Siguiente: fijar explícitamente la lista extra vacía solo en el INI del host y repetir ambos controles con el mismo host y binarios.

## Checkpoint 9 · Corrección del fixture y negativo repetido

La [configuración upstream fijada](https://github.com/ThirteenAG/Ultimate-ASI-Loader/blob/3444a8a9be09f1d7da2a215e5619849007bac18c/source/loader/core/loader.hpp#L43) predetermina `modloader\\modloader.asi` en la lista extra. Se añadió `LoadExtraPlugins=` únicamente al INI de prueba. No se alteraron el host, Core, UAL ni los controles del sistema. Un primer comando de repetición tuvo un error de sintaxis en el envoltorio PowerShell antes de lanzar ningún proceso; se corrigió el comando y se mantuvieron los mismos criterios.

Tres negativos con la configuración corregida: **3/3**, salidas 0 y sin stderr ni timeout (125, 85 y 83 ms). Cada log confirmó UAL 10.1.0 Win32, un disparo por Sleep, finalización y ausencia de carga de Core, errores o plugin extra. Los hashes de entrada permanecieron iguales. Siguiente: positivo con el mismo INI y `LoadPlugins=1`.

## Checkpoint 10 · Controles finales y liberación del turno

El fixture corregido en `41389685e7803c4a5621469a5d9a11f7c34cd566` pasó **3/3 negativos y 3/3 positivos** en procesos frescos con UAL oficial Win32 v10.1.0 (`3444a8a`). Se usó Core Release de `99bc376ec7ab151c21a8b80abed0af9a23f1a303`. Los seis procesos salieron con código 0, sin stderr ni timeout. El positivo final tardó 92, 83 y 78 ms incluyendo arranque y salida. No se forzó una descarga en caliente: UAL queda fijado durante la vida del proceso.

- Negativo, `LoadPlugins=0`: el ASI estaba disponible en `scripts`; no se mapeó antes ni después de Sleep.
- Positivo, `LoadPlugins=1`: el ASI estaba ausente antes de Sleep. Después UAL lo mapeó desde la ruta esperada y las tres exportaciones estaban disponibles. El host nunca invocó InitializeASI y Core pasó a `UnrecognizedBuild` con el diagnóstico acotado esperado, que se conservó tras un segundo Sleep. UAL registró un único disparo desde `.text`, un arranque sin el marcador de loader lock y una carga del ASI, coherente con el filtro y el contrato de la fuente fijada. El estado y el log del plugin son evidencia de inicialización, no un recuento independiente de llamadas al callback ni una medida directa del lock de Windows.
- Ningún intento de plugin extra ni error de carga en la serie final. El log `dinput8.log` fue el único archivo nuevo en cada escenario. Se cotejaron antes y después los hashes del host, DLL, ASI e INI. ZIP UAL `260cc5da8486c4857081bc311b87c582e811887d4da4090d2bf789cada7e54f5`; DLL `8ad504e4047ade8e7cd2915930b995830d944e3d4b5e80a70d630cfc990e2d4d`; Core Release `b223a0c109cd7232660f445fdd27f2e82e939e4027bbc68fb4f456c1fb386a13`; host `6d7817a3424ab546f21e7f00d99d7745e8a26da9283cdebbc5289c5069414e90`. La firma Authenticode sigue sin confianza de raíz local; no se cambió ninguna política.

### Recursos del proceso sintético

Rangos en la serie final, tres muestras por fila. Los tiempos y contadores corresponden al host con el loader y su log, no al juego ni a un perfil aislado de los costes de Core.

| Escenario y punto | Handles | Privada, bytes | Working set, bytes | Pico de compromiso, bytes |
|---|---:|---:|---:|---:|
| Negativo tras Sleep | 140–141 | 2.998.272–3.006.464 | 9.351.168–9.388.032 | 2.998.272–3.006.464 |
| Positivo tras Sleep | 146–151 | 3.170.304–3.284.992 | 10.059.776–10.227.712 | 3.272.704–3.289.088 |
| Positivo tras segundo Sleep | 145–151 | 3.203.072–3.317.760 | 10.096.640–10.260.480 | 3.272.704–3.321.856 |

Handles tras el segundo Sleep por proceso: 151→151, 146→145 y 146→145. La memoria privada subió 32.768 bytes en ese intervalo en los tres positivos. Son observaciones del proceso completo; la muestra no permite atribuir la diferencia ni concluir ausencia de fugas. La prueba valida este proxy y este ASI Release en el escenario sintético; no cubre otros proxies, mods reales, rendimiento en GTA ni un ciclo de descarga en caliente de UAL.

El único ajuste desde la reanudación, aparte del informe, fue `LoadExtraPlugins=` en el fixture. Se libera el turno. No se modificó código funcional, se activaron parches de Core, se fusionaron ramas ni se accedió a GTA. La auditoría independiente y las demás puertas pre-GTA siguen pendientes. **NO APROBADO PARA INSTALAR EN GTA.**
