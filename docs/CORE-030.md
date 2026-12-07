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
