# Adenda — SHA actuales de las ramas revisadas (2026-12-01, Costa Rica)

Complementa `REVISION_TECNICA_CORE_2026-12-01.md` (commit `c50587f2dc2eff66d34d5be16334b06f8c71b4af`). Solo documentación.

Después de escribir el informe, el propietario publicó `AGENTS.md` en varias ramas. Verifiqué con `get_commit` que cada commit nuevo añade únicamente ese archivo (11 líneas):

| Rama | SHA revisado | SHA actual | Cambio |
|---|---|---|---|
| core-002 | `2310ccec1fa44d7eab154719ac58b038b759ca0a` | `e5305fe62726e1609834be134b7f0fa9c5a37a95` | solo `AGENTS.md` añadido |
| boot-001 | `21c7b3e63e598bee04b271ab5298c3a2cd55d59f` | `32757d8edc6eed0080d5babeb081bb38c2638e4d` | solo `AGENTS.md` añadido |
| main | `fb4f9e608772c5def3c366212b638425804f9c8d` | `fb4f9e608772c5def3c366212b638425804f9c8d` | sin cambios |
| core-001 | `39371637008bbf4a9efe2f3cbafee14ee2042d7e` | `b0dec1f681f856fd724335d064e5219e7567b7f1` | no verificado (se asume el mismo tipo de cambio) |
| vis-002 | `b91251a542cb64b758335194c6f0626651d499a4` | `5c60fe54bdeb7b249c16845cf65407fd2f9ecd90` | no verificado |

Conclusión: los hallazgos 1–3 siguen vigentes para el código de `core-002` y `boot-001`. Limitación: no comprobé que el padre de cada commit nuevo sea exactamente el SHA revisado, solo que cada uno modifica un único archivo.
