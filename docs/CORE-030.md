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
