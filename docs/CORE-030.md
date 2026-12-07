# CODEX-CORE-030 · candidato pre-GTA

Estado: investigación y reserva de compilación local. Base `b50eab6097a0ebe6cc7ab810af93306e86e22482` (CORE-029). Seguimiento: issue #39.

| Rama | Tip verificado | Relación con CORE-029 |
|---|---|---|
| freebuff/core-029 | b50eab6 | Base integrada: presupuesto, scheduler de streaming, temporización, registro y candidatos desactivados. |
| chatgpt/limit-003-retain-lease | 62e999f | Tres commits encima de la base. Incluye 285d731 y retiene lease ante fallo incierto. Prioridad #38: ciclo de vida terminal. |
| opencode/core-limit-002 | 285d731 | Dos commits encima de la base, ya en LIMIT-003. |
| vibe/core-fix-001 | c78d07c | Un commit de timecycle sobre la base. |
| kilo/core-lod-003 | dd39a25 | Encima de FIX-002; elimina la suite RENDER-001. Revisar API y cobertura antes de incorporar. |
| codex/compat-012-native-candidate | 94aa1a4 | Ancestro de la base; sus puertas de productor, reinicio y loader siguen vigentes. |
| codex/core-stream-002 | 40ed002 | Historial paralelo; contiene capturador, smoke sintético y documentación. Revisar ese bloque sin traer su historial común divergente. |

El clon y el inventario se verificaron localmente. Git con OpenSSL resolvió el fallo de credenciales de Schannel. MSVC 14.44 y CMake están presentes; aún no se ejecutaron compilaciones ni pruebas. Siguiente paso: contrastar los cambios del pool y de los candidatos independientes, corregir defectos con pruebas y validar fuera de GTA. Admisión nativa bloqueada.

## Revisión de integración

- LIMIT-003 conserva el lease ante escritura o publicación incierta, pero hay tres expectativas heredadas que afirman lo contrario. Además, release ignora un retorno false, el rollback del registro borra el token aun si lanza y el journal se copia tras comenzar a escribir. Se requieren regresiones antes de dar la rama por validada.
- FIX-002 es un bloque independiente. LOD-003 cambia el tipo público y elimina 425 líneas de pruebas del selector existente. La integración se pospone mientras se preserve esa API y se contraste la cobertura.
- La copia de trabajo y el inventario Git están disponibles mediante OpenSSL. El push de prueba no consiguió credenciales locales. El conector sí publicó y leyó este checkpoint y se usará para publicar árboles verificados si el push sigue indisponible.

## Primer incremento funcional

Se integraron LIMIT-001/002/003 una sola vez y FIX-002 por separado. El pool reserva un registro de cuarentena y prepara el journal y buffers antes de los callbacks. Conserva los tokens inciertos, bloquea el mismo pool y rangos solapados, rechaza reentrada y sella admisión durante apagado lógico. La compilación inicial detectó C4127 bajo /WX en dos comparaciones constantes de FIX-002; se verifican en compilación con static_assert. MSVC 19.44, SDK 10.0.26100.0, CMake Win32, ASI de arranque pasivo y CTest Release: 50/50. Debug y compilador secundario pendientes en este checkpoint. El contrato portable no acredita pinning del módulo o exclusión en GTA. Siguiente: streaming, propiedad de rangos y matriz de validación final.

## Segundo incremento funcional

Se incorporaron el capturador PDH y su smoke sin el workflow de STREAM-002. El smoke local de Windows PowerShell 5.1 pasó con ocho muestras nominales, dos procesos homónimos, marcas, PID incompatible y salida/reemplazo del proceso observado. RemoteSigned se aplicó solo al proceso de prueba. STREAM-001 rechaza desbordamientos de memoria residente antes de mutar la cola o la residencia y satura bytes acumulados de expulsión. NATIVE-001 verifica lecturas posteriores, conserva reclamaciones de rango tras escrituras parciales y posee sus propios identificadores y bytes de reemplazo. VIGIL-001 rechaza elapsed negativo a 30/40/60 FPS.

Win32 Release y Debug: 50/50 cada uno. Dumpbin confirma PE32 i386. El primer intento de ASan falló al enlazar el probe Debug por VCASAND.lib; se está comprobando la ruta RelWithDebInfo. GCC UCRT64 16.2.0 falla al invocar cc1plus incluso con un programa mínimo y temporales dentro del workspace. Ningún resultado de laboratorio acredita carga en GTA.

## Entrega · 2026-12-07

Fuente funcional probada: `4ea5868922d334c464ec27713f5193365ffa8b51`. El checkpoint `b3848b899dff250b92f50c7530115647785b39a5` añade documentación a esa fuente. Se verificó por Git que el árbol publicado coincide con el árbol local. Estado: **candidato validado en host Win32 x86; bloqueado para GTA**.

| Área | Implementado y verificado | Pendiente de acreditación |
|---|---|---|
| #27, #34 · correcciones del motor | FIX-001 y AIM-001 se conservan de CORE-029. Se añade FIX-002 para los casos de columna de iluminación ausente, con pruebas Release activas. | Firma y perfil nativos de los puntos de aplicación, más comparación con datos y comportamiento del motor. |
| #28 · memoria y streaming | Se conservan MEM-001 y el scheduler de capacidad fija. Se rechaza overflow al insertar o redimensionar residencia, con cola intacta, y se satura el contador de bytes expulsados. Capturador PDH incorporado para el análisis externo. | Presupuesto coordinado con ampliaciones de pools, confirmación de descarga en el consumidor real, y comparación HDD y de frametimes con línea base. |
| #29, #35–38 · límites y cuarentena | LIMIT-001/002/003 integrados. Reserva de 16 registros antes de adquirir lease, hasta 64 parches y 64 KiB de bytes originales por transacción. Un rollback incierto conserva journal, tokens y reclamo; nuevo trabajo solapado o del mismo pool se rechaza. Apagado lógico sella admisión y rechaza descargar mientras haya trabajo activo o cuarentena. La prueba mantiene separadas la publicación y la liberación de lectores. | Un proveedor real debe garantizar exclusión no revocable, tokens y lifetime hasta fin de proceso, y el mecanismo de permanencia del módulo. Faltan tamaño y consumidores acreditados del pool, retirada, presupuesto global y firma del build. El plan PtrNodeDouble conserva carácter descriptivo. |
| #30, #33 · temporización | Se conservan la corrección por tiempo y el pacer. La regresión de reloj se rechaza sin esperar, con 30/40/60 FPS sintéticos. El alcance Police previo permanece en CORE-026. | Reloj y callsite nativos, pausas, misiones y A/B de frametimes en un entorno autorizado. |
| #31, #32 · render | RENDER-001 y su API original conservan su suite; RENDER-002 conserva pruebas de restauración de estado. | LOD-003 cambia tipos y reemplaza la suite anterior. La revisión estática detectó reducción de índices a 16 bits sin límite de entrada, recorrido lineal incluso cuando el id está ausente y ausencia de rechazo de tiempos no finitos. Reconciliar API y tests antes de incorporarlo. SkyGfx y Project2DFX siguen sin paridad acreditada. |
| #39 · ownership y ABI | NATIVE-001 verifica la escritura y la restauración en buffers; una escritura parcial o no verificable mantiene el rango. Se preservan consumidores sintéticos, ABI C/C++ x86, registro, fallos inyectados, pasarela y hosts de convivencia. CORE-016 ya aportaba el modelo relevante a la base; los dos commits exclusivos son de informe. | COMPAT-012 exige productor y reinicio cooperativos, loader e identidad acreditados, auditoría independiente del SHA funcional y autorización explícita. No hay adopción ni dependencia obligatoria en otros módulos. |

### Evidencia reproducible

- MSVC 19.44.35230, Windows SDK 10.0.26100.0, CMake VS 17 Win32 con `BUILD_TESTING=ON` y `VCP_BUILD_ASI=ON`. Compilación Release y Debug exitosa; **50/50** suites en cada configuración. Incluye 136 comprobaciones del host privado de Traffic por configuración, carga/descarga de la ASI pasiva, ABI C y C++, fallos de E/S, recursos, conflictos, recuperación y reentrada. El parser ejecutó 8192 mutaciones más 512 truncamientos PE, semilla `C0DEC003`.
- AddressSanitizer MSVC Win32, `RelWithDebInfo`, `VCP_BUILD_ASI=OFF`, `/EHsc /fsanitize=address /Zi`, enlace `/INCREMENTAL:NO` y `ASAN_OPTIONS=quarantine_size_mb=1:halt_on_error=1`. El runtime i386 instalado se puso junto a los ejecutables de prueba. **48/48** suites en la configuración instrumentada, que incluyen las 16 pruebas del subconjunto dirigido. El intento inicial Debug quedó condicionado por la ausencia de `VCASAND.lib`.
- PowerShell 5.1, smoke `tests/stream_capture_smoke.ps1`: ocho muestras nominales, distinción por PID con dos procesos del mismo nombre, episodio, rechazo de PID/nombre incompatible y marca tardía, salida y reemplazo del proceso. La captura PDH no mide frametimes ni acredita una mejora de rendimiento en GTA.
- GCC UCRT64 16.2.0: CMake no completó el probe; la compilación mínima falló al invocar `cc1plus` incluso con temporales de trabajo. WSL no inició sesión. Sin segunda compilación ni UBSan local.
- `dumpbin /headers /exports /dependents` confirmó PE32 i386 y seis exportaciones de bootstrap/identidad en Release. SHA-256 Release `08EAEC261531DCB7DC2526E53ABF432406C024049AB6A7241916F8D63739393B`; Debug `653AB3F9E5D212A82EEB35C69019CFEEFA1A952C2C015473DA34F08367DC4207`. El binario es de diagnóstico para host aislado. `InitializeASI` sigue limitado a inspección de identidad y diagnóstico.

```powershell
cmake -S . -B build-win32 -G "Visual Studio 17 2022" -A Win32 -DVCP_BUILD_ASI=ON -DBUILD_TESTING=ON
cmake --build build-win32 --config Release --parallel 4
ctest --test-dir build-win32 -C Release --no-tests=error --output-on-failure
cmake --build build-win32 --config Debug --parallel 4
ctest --test-dir build-win32 -C Debug --no-tests=error --output-on-failure
```

El costo añadido al pool está fuera de la ruta por fotograma y se reserva antes de cualquier byte escrito. El scheduler conserva almacenamiento fijo. Las mediciones sintéticas no sustituyen una línea base de CPU, RAM, I/O y frametimes a 30 FPS. La primera versión estable sigue bloqueada por acreditación nativa, integración con el loader real, auditoría independiente y las puertas de autorización y prueba pasiva. Sin merge a main, parches nativos activos, ejecución de GTA, cambios en otros mods ni CI de pago.
