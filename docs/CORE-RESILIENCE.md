# Suite experimental de resistencia de Vanilla Core Plus

Base elegida: `94aa1a4e30c802d83ee11385ec95e118bafc274f` (COMPAT-012), verificada en GitHub y en checkout local limpio. Rama experimental `codex/core-resilience`. Esta base reúne el núcleo portable, el gateway de ABI experimental, los hosts de consumidores y el host ASI para ejecutable desconocido. No se trasladan hooks, módulos activos ni código de integración nativo.

Revisados AGENTS del proyecto y Hub, WORKFLOW, TASKS, PROJECTS, ECOSYSTEM-001 y el protocolo pre-GTA. La suite comprobará únicamente productores y consumidores de prueba, propiedad de recursos y bajas en host aislado. No cambia las dependencias ni el comportamiento de los mods. No autoriza instalar Core o probarlo en GTA.

Se encontró Visual Studio Build Tools con MSVC y los archivos de runtime ASan i386. Su funcionamiento todavía debe demostrarse. Plan: reutilizar fixtures existentes, registrar muestras tras calentamiento, usar un control de retención deliberada y someter los hosts a pruebas con límite de tiempo.

## Suite implementada

[Fuentes a probar](https://github.com/castrorios98/vanilla-core-plus/commit/f0a1ca82fe90a517cf5163fa18c331e805cbea2d) `f0a1ca82fe90a517cf5163fa18c331e805cbea2d`, árbol `3e44d0b078b24367a6e356d93578738d4ff4a165` igual al índice local. Cambios en CMake opt-in y tres archivos en tests. El host existente conserva su modo predeterminado, oráculos de estado y log, inicialización concurrente, descarga y mapa de imagen. El conector rechazó la primera creación de commit por el nombre del campo de repositorio; se corrigió el argumento y se verificó la referencia sin forzarla.

- Portable: dos ventanas de calentamiento y ocho de 40 reinicios, 16 clientes Tick por época, rechazo de duplicados, saturación, bajas caducadas, retirada ocupada y verificación de entrega. También satura anillos de log y frametime y el registro por rangos sintéticos.
- Host: 60 pares de inicialización/descarga (módulo pasivo y fixture de fallo) por ventana; una de calentamiento y ocho observadas. Se registran memoria privada, working set, pico y handles.
- Control de recursos: probar la misma reserva con y sin liberar antes de la muestra. Se retienen deliberadamente 1 MiB comprometido y un evento por intervalo y al final se liberan. El umbral privado sólo señala crecimiento sostenido; las muestras brutas se conservan.
- Coste: mediana de tres lotes de 4096 publicaciones con cero y 16 callbacks triviales por ventana. No se usa como puerta de FPS.

Turno local reservado.

## Validación cruzada en curso

Configuración local Win32 aceptada por MSVC 19.44.35230.0 y Windows SDK 10.0.26100.0; la compilación serial de Release está en curso. Se publicó y verificó [el workflow experimental](https://github.com/castrorios98/vanilla-core-plus/blob/f4c99525a5a753ea1801ebf0a8e2202b9c847e1a/.github/workflows/core-resilience.yml) para ASan, LSan y UBSan sobre la suite portable en Linux. Sólo se activa en esta rama y no consume turno de compilación en el equipo. El run y el resultado aún se deben verificar.

## Primer CTest Release y corrección localizada

La compilación terminó. CTest Release pasó 21/22. Falló únicamente el estrés portable al llenar el registro: el fixture reutilizó el mismo par identificador/propietario en direcciones diferentes. El host de resistencia y ambos controles de recursos pasaron. El control retenido marcó +8 handles y aproximadamente +8 MiB privados y recuperó su base después de liberar. El host conservó 71 handles y su memoria privada pasó de 1 212 416 a 1 269 760 bytes, con meseta en las cinco últimas muestras. La secuencia se detuvo antes de Debug. Se corregirán las identidades del fixture, preservando la semántica del registro y su control de duplicado.

## Fixture de saturación corregido

El registro considera globalmente único el ID, incluso si el rango es disjunto. Se generó un ID distinto por entrada en el fixture y se conservó un duplicado exacto y un solapamiento como controles negativos. No cambió `src/patch_registry.cpp`. [Fuentes corregidas](https://github.com/castrorios98/vanilla-core-plus/commit/a631bc7a6feaaa305780febdfa91274d6742ca87) `a631bc7a6feaaa305780febdfa91274d6742ca87`. Se mantiene el turno serial.

## Release verificado y frontera de la ABI

Win32 Release pasó 22/22 con la corrección, incluidos los tres escenarios nuevos. El host conservó 71 handles y pasó de 1 179 648 a 1 257 472 bytes privados, con meseta en las cuatro últimas muestras. El estrés portable conservó 70 handles y 1 105 920 bytes en todas las ventanas. El run Linux [47042557724](https://github.com/castrorios98/vanilla-core-plus/actions/runs/47042557724) configuró pero no compiló el gateway: su cabecera define explícitamente Win32 x86 como única plataforma soportada. No se ejecutaron sanitizadores en ese run. Para la suite común se usará el coordinador portable que el gateway ya consume. El contrato de ABI Win32 conservará sus pruebas existentes.

## Harness portable corregido; Debug del paso intermedio

Win32 Debug pasó 22/22 en las fuentes intermedias, incluida la detección de retención de los controles. Para la revisión final se sustituyó exclusivamente el uso de la ABI Win32 en el nuevo test por el coordinador portable existente. El mismo escenario comprueba la época y fase de cada entrega, bajas caducadas, recuperación de ranuras y retirada con clientes; las pruebas Win32 existentes conservan la cobertura de la ABI y de sus hosts. [SHA final de fuentes](https://github.com/castrorios98/vanilla-core-plus/commit/43f7b9b63f5faa1198d16998f8fd4bc14969dde8) `43f7b9b63f5faa1198d16998f8fd4bc14969dde8`, árbol `f90b6b12938512fbf17381dc8b5da91f7d636a99` igual al local. Se repiten las configuraciones sobre este SHA.

## Revalidación final de Win32 y Linux

Sobre `43f7b9b63f5faa1198d16998f8fd4bc14969dde8`, CTest completo pasó **22/22 Release (1,71 s)** y **22/22 Debug (2,93 s)**, con los tres casos nuevos. El host mantuvo 71 handles. La memoria privada tras calentamiento fue de 1 204 224 a 1 257 472 bytes en Release, y de 1 265 664 a 1 363 968 bytes en Debug. Ninguna serie cumplió el umbral de crecimiento persistente. En ambos controles retenidos hubo +8 handles y recuperación de la base privada y de handles al liberar.

En [Actions 47042805843](https://github.com/castrorios98/vanilla-core-plus/actions/runs/47042805843) se verificó checkout del mismo SHA, GNU 15.2.0, compilación instrumentada y **7/7** en Linux con ASan, detección de fugas activada y UBSan. No se reportó diagnóstico. La comprobación de handles y memoria privada del host Windows queda separada de LSan.

## Primer sondeo MSVC ASan

El runtime i386 instalado se localizó. CMake usó Debug para comprobar el compilador e intentó enlazar `VCASAND.lib`, que no está disponible (LNK1104). No llegó a compilar ni ejecutar pruebas instrumentadas. Se reintentará en un directorio nuevo con la comprobación y las configuraciones limitadas a Release, pues están presentes `vcasan.lib` y el runtime i386 correspondiente. No se cambiará ni instalará la toolchain.

## Reintento de ASan y bandera de compilación

CMake configuró y enlazó su prueba Win32 Release con ASan. La compilación de la suite se detuvo en C4530/C2220 al sustituir `CMAKE_CXX_FLAGS`: faltaba `/EHsc` para el código de biblioteca estándar. No se ejecutó ese binario. Se restaurará el modelo habitual de excepciones en el comando de compilación instrumentado, manteniendo `/WX` y sin tocar las fuentes.

## ASan Win32 compilado; el cargador no encontró una dependencia

Los tres objetivos y sus módulos instrumentados compilaron en Release. El enlazador advirtió LNK4302 sobre símbolos de diagnóstico (`/DEBUG`). CTest intentó lanzar los tres casos y devolvió `0xc0000135` antes de entrar en sus oráculos. `dumpbin /dependents` confirmó la importación de `clang_rt.asan_dynamic-i386.dll`; el archivo existe en la toolchain, pero incluir esa ruta en el PATH del comando no bastó para la ejecución en este entorno. Se probará la resolución colocando una copia verificada del runtime ya instalado junto a los ejecutables en el directorio aislado de esta compilación, sin instalar nada en Windows.

## ASan Win32 ejecutado; señal sólo en el host instrumentado

La DLL app-local permitió ejecutar. Con ASan por defecto, el estrés portable y el control equilibrado/retención pasaron (2/3 del conjunto). El host terminó sus comprobaciones funcionales sin diagnóstico ASan ni aumento de handles (99 constantes), pero el detector de memoria privada marcó crecimiento de 299 290 624 a 418 099 200 bytes (+118 808 576), y el test falló por ese oráculo. El dato no atribuye por sí mismo una fuga. La diferencia con Win32 ordinario permite contrastar la hipótesis de cuarentena del asignador de ASan con una repetición dirigida, conservando la corrida por defecto como evidencia.

## Resultados finales reproducibles

**Rama probada:** `codex/core-resilience`. **SHA exacto de pruebas:** `43f7b9b63f5faa1198d16998f8fd4bc14969dde8`. **Árbol de ese commit y del índice local verificado:** `f90b6b12938512fbf17381dc8b5da91f7d636a99`. Los checkpoints posteriores sólo añaden documentación. Pruebas locales con CMake 3.31.6-msvc6, MSVC 19.44.35230.0 y Windows SDK 10.0.26100.0. El ejecutable host y su ASI se verificaron en ambas configuraciones como PE32 i386 (`014C/010B`). Los binarios quedaron en el workspace aislado.

| Entorno y alcance | Resultado |
| --- | --- |
| Win32 Release, CTest completo | 22/22, 1,71 s |
| Win32 Debug, CTest completo | 22/22, 2,93 s |
| Linux GNU 15.2.0, suite portable con ASan/LSan/UBSan | 7/7, 1,31 s, sin diagnósticos. [Actions 47042805843](https://github.com/castrorios98/vanilla-core-plus/actions/runs/47042805843) |
| Win32 MSVC ASan Release, cuarentena predeterminada | 2/3. Pasaron estrés portable y controles. Host: falló el detector de crecimiento privado, sin diagnósticos de acceso de ASan. |
| Win32 MSVC ASan Release, sólo host, cuarentena global 32 MiB y local 256 KiB | 1/1 en una comparación diagnóstica con ambos límites confirmados en el log. No reemplaza la corrida predeterminada. |

**Carga por configuración.** El host ensayó 540 pares, 60 de calentamiento y 480 observados. Cada par carga, inicializa con ocho llamadas concurrentes y descarga el ASI en host desconocido y la DLL de fallo de inspección. Total: 1 080 ciclos de módulo por configuración. El escenario portable completó 400 reinicios, 80 de calentamiento y 320 medidos, con 16 altas y 16 bajas Tick por reinicio más un suscriptor de reinicio. Los controles comprobaron entrega exacta, retirada ocupada, ausencia de entrega tras baja, época previa rechazada, saturación y recuperación. Se verificaron las vueltas de log y frametime y el registro lleno. La instrumentación de Windows sólo observa su propio proceso.

### Recursos tras calentamiento

Cada serie está en KiB privados comprometidos (`PrivateUsage / 1024`), con el primer punto tomado después de calentar. Working set y pico de compromiso se registran como columnas separadas en CTest. Un aumento de working set o pico puede coexistir con liberación de objetos. La memoria comprometida tampoco distingue objetos vivos de páginas retenidas por un asignador. [Contadores de memoria de Windows](https://learn.microsoft.com/en-us/windows/win32/api/psapi/ns-psapi-process_memory_counters_ex)

| Proceso | Handles en sus nueve observaciones | KiB privados por observación (0–8) |
| --- | ---: | --- |
| Portable Release | 70 | 1084 en todas |
| Portable Debug | 70 | 1080 en todas |
| Host Release | 71 | 1176, 1204, 1228, 1228, 1228, 1228, 1228, 1228, 1228 |
| Host Debug | 71 | 1236, 1236, 1260, 1260, 1260, 1260, 1264, 1332, 1332 |
| Host ASan predeterminado | 99 | 292276, 304724, 320252, 334752, 349256, 362728, 380296, 393764, 408300 |
| Host ASan cuarentena acotada | 100 | 291356, 303900, 316440, 317692, 317928, 318160, 318380, 318604, 318864 |

El control equilibrado mantuvo su línea base. El control retenido sin ASan pasó de 70 a 78 handles, sumó 8 MiB comprometidos por `VirtualAlloc` más 16 KiB de variación observada y volvió exactamente a su base al liberar. Con ASan predeterminado el control también detectó y liberó las retenciones inducidas. Los handles son un recuento neto. La descarga se verificó en cada ciclo y se tomaron muestras con los threads reunidos y ambos módulos descargados.

El host ASan predeterminado creció 113,3 MiB tras calentamiento, mientras que la repetición con cuarentena acotada creció 26,9 MiB y se aplanó después de las primeras tres ventanas. El crecimiento estándar de Release y Debug fue de 52 y 96 KiB. La sensibilidad a la cuarentena apoya la hipótesis de retención del asignador instrumentado; la serie por defecto queda como fallo del oráculo y no acredita por sí sola una fuga del código. Tampoco se puede excluir una fuga pequeña por debajo de la resolución o un modo no ejercitado. La comparación acotada cambia la ventana de detección de usos tras liberar. LSan sólo se ejercitó en Linux portable. El runtime de Windows informó avisos de interceptación para `atoll` y `strtoll` en la repetición verbosa, y el enlace emitió LNK4302 por información de depuración incompleta. [Limitaciones de ASan de MSVC](https://learn.microsoft.com/en-us/cpp/sanitizers/asan-known-issues?view=msvc-170)

### Coste de callbacks y posible acumulación

Cada ventana informa la mediana de tres lotes de 4096 publicaciones del coordinador, primero vacío y luego con 16 callbacks triviales que comprueban fase, época y secuencia. La publicación incluye el despacho y las comprobaciones de entrega del fixture. No mide trabajo de mods ni coste por frame en GTA.

| Configuración | Vacío, rango de las ocho medianas (ns/publicación) | Con 16, rango (ns/publicación) | Mediana de ventanas 1–3 → 6–8 con 16 |
| --- | ---: | ---: | ---: |
| Release | 14,26–16,19 | 99,56–122,31 | 100,51 → 100,42 |
| Debug | 244,24–255,13 | 487,31–493,77 | 489,21 → 492,60 |

La pequeña diferencia entre grupos Debug (0,69 %) no permite separar variación normal del planificador de una deriva real en esta prueba. Release no mostró un aumento entre los grupos.

### Reproducción

Usar un checkout aislado del SHA indicado y Visual Studio con MSVC Win32. Compilar y probar de forma serial.

```powershell
cmake -S . -B build-resilience -G "Visual Studio 17 2022" -A Win32 -DBUILD_TESTING=ON -DVCP_BUILD_ASI=ON -DVCP_BUILD_RESILIENCE_TESTS=ON
cmake --build build-resilience --config Release --parallel 1
ctest --test-dir build-resilience -C Release --parallel 1 --no-tests=error -V
cmake --build build-resilience --config Debug --parallel 1
ctest --test-dir build-resilience -C Debug --parallel 1 --no-tests=error -V
```

Añadir `-L resilience` para los tres casos experimentales. En Linux, el workflow de esta rama especifica las opciones de sanitizadores. Para MSVC ASan se usó un build separado Win32 con `-DCMAKE_CONFIGURATION_TYPES=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release`, `-DCMAKE_CXX_FLAGS="/DWIN32 /D_WINDOWS /GR /EHsc /fsanitize=address /Zi"` y `/INCREMENTAL:NO` para enlazar ejecutables y DLL. Se construyeron `vcp_resilience_tests` y `vcp_asi_smoke_host` (incluidos sus módulos). El runtime i386 existente, con SHA-256 `73B8130EC44BA2A0C37A2519B8D377EE0C8E69789750869A59C06D2C940B31D1`, se copió junto a los binarios de prueba en el build aislado. Se usó `ASAN_OPTIONS=halt_on_error=1` en la corrida predeterminada y se añadieron `quarantine_size_mb=32:thread_local_quarantine_size_kb=256:verbosity=1` para la comparación dirigida, sin cambiar el código. CTest tiene tiempos máximos de 90 s (portable), 30 s (controles) y 120 s (host).

Turno local liberado. No se ejecutó GTA, no hubo cambios en el motor, elevación, instalación de componentes ni merge. La prueba acotada no acredita estabilidad prolongada, coexistencia en juego ni una puerta pre-GTA de instalación.
