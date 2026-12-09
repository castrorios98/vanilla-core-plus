# FREEBUFF-CORE-048 — Primer piloto nativo de Game Diagnostics

**Issue:** [#53](https://github.com/castrorios98/vanilla-core-plus/issues/53)
**Rama:** `freebuff/core-048`
**Base:** `freebuff/core-047` `e710e2b4c8a826d3beaa89e2c731e13ccb35c1f1`
**Estado:** CANDIDATO PORTABLE ejecutado en host. Sin hooks, sin GTA, sin instalación, sin merge.

## 1. Qué añade respecto a CORE-047

CORE-047 dejó el registrador puro y sin escritura. CORE-048 le añade la
tubería que falta para un piloto pasivo usable:

- `DiagnosticsSession`: une el registrador, un sumidero de log, la captura de
  incidentes y la reutilización de huecos.
- `DiagnosticLogSink` + `FileLogSink`: escritura por bloques, rotación acotada
  y recuperación parcial tras un cierre abrupto (el archivo se abre en modo
  append y cada sesión añade una cabecera nueva).
- `SourceAvailability` + `StreamingView`: contrato de fuentes verificadas, sin
  direcciones compiladas.
- Configuración `[GameDiagnostics]` en el parser INI con umbrales validados.
- Reutilización de los 16 huecos de incidentes tras exportarlos
  (`releaseCompletedIncidents` / `releaseAllIncidents`).

El camino caliente (`observe`) sigue sin E/S ni asignación. Solo `service()`
y `close()` escriben, en bloques de hasta 32 KiB, con vaciado cada 5 s o al
completar una ventana de captura.

## 2. Fuentes verificadas y huecos

Se consultaron únicamente fuentes públicas; no se reutilizó código de ninguna.

| Grupo | Fuente pública | Dirección documentada | Estado en esta entrega |
| --- | --- | --- | --- |
| Presupuesto de streaming | SAEncyclopedia C2 (verificado) | `0x008A5A80` (techo), `0x008E4CB4` (usado) | contrato de solo lectura, sin activar |
| Peticiones en curso | SAEncyclopedia C2 | `0x008E4CB8` (modelos pedidos), `0x008E4BA0` (prioridad) | sin semántica acreditada, no se usa |
| Límites de pools | III.VC.SA.LimitAdjuster (GPL-3) | pools.ini / `OpenLA_GetLimit` | sin activar, sin hook |
| CStreaming | plugin-sdk (DK22Pac) | símbolos documentados | sin activar |
| Frametime | reloj monotónico del llamante | n/a | disponible |
| Memoria, E/S, luces, contenido | contadores del propio adaptador cooperativo | n/a | solo si se entregan |

Ninguna dirección se compila en el núcleo. `makeStreamingObservation` solo rellena
el grupo de memoria a partir de una vista validada; el resto queda no observable.
La integración nativa **no se activa**: no hay hook, no hay lectura de memoria del
juego y `asi_entry.cpp` no llama a la sesión. Falta la puerta pre-GTA
(fingerprint acreditado y autorización).

## 3. Almacenamiento acotado y rotación

- Buffer en memoria fijo de 32 KiB (`kMaxPending`); sin heap.
- `FileLogSink`: append en modo `"ab"`, rotación a `.1`, `.2`, ... hasta
  `RotateFiles` (0..8). Al alcanzar `MaxBytes` se rota o se cierra si no se
  puede.
- Un cierre abrupto deja el archivo legible; la siguiente ejecución añade una
  cabecera de sesión nueva.
- Pérdidas contabilizadas: `bytes_dropped`, `blocks_refused`, `flush_failures`.
- Los 16 huecos de incidentes se reutilizan tras exportarlos, así que una
  partida larga no crece en RAM ni descarta incidentes por saturación.

## 4. Configuración INI

Nueva sección `[GameDiagnostics]`, validada como el resto:

```
[GameDiagnostics]
Enabled = 0
TargetFps = 30
MinFps = 24
RecoveryFps = 27
SpikeMillis = 120
SpikeRepeats = 3
SustainFrames = 30
WarmupFrames = 60
MaxIncidents = 16
CooldownSeconds = 5
PreWindowSeconds = 15
PostWindowSeconds = 15
MaxLogKiB = 1024
RotateFiles = 1
```

`Enabled = 0` por defecto: no se crea ningún archivo y no hay E/S. La ruta del
log la decide el llamante; no se aceptan rutas en el INI para no ampliar el
parser de texto.

## 5. Pruebas

`tests/diagnostics_session_tests.cpp` — 47 comprobaciones:

- S01 validación de la configuración del log.
- S02 cabecera, incidente y líneas de fuentes en un sumidero en memoria.
- S03 el camino de frame no escribe; solo `service()` / `close()`.
- S04 rotación real en disco con 2 archivos.
- S05 contabilidad de fallos de E/S.
- S06 25 episodios de presión: 0 descartes y huecos reutilizados.
- S07 frames en pausa suprimidos pero contados.
- S08 cierre idempotente y sumidero nulo.
- S09 parseo INI válido, duplicado rechazado, valor inválido rechazado, desactivado por defecto.
- S10 conversión de la vista de streaming verificada.

Suites anteriores: `vcp_diagnostics_tests` 174/174 y `vcp_core_tests` pasan.
Verificado en MSVC (host) y GCC 13.3 (WSL), Release, sin ASan.

## 6. Límites

- Sin fuente nativa acreditada ni hook: la sesión solo funciona si el llamante
  entrega `FrameObservation`. No hay medición en GTA.
- Sin medición en HDD real: la rotación y el tamaño se prueban en disco del
  host.
- La recuperación parcial depende de que el archivo se abra en append; un
  truncamiento del sistema de archivos no se detecta.
- `stream.ini` (presupuesto 13 824 000 bytes) se documenta pero no se lee.

## 7. SHA-256

```
9632686b1bbfa45509a7b759d3e591243af152b88f250689cc629804ca250822  include/vcp/game_diagnostics.hpp
8601f1ed14a42ec7ce520b1eb8a79acb803ccbb33837cd7895d7489395956607  src/game_diagnostics.cpp
d5abc05abca58b1b74573b7a2e89c72e098a87c4e49722e7f6feff20fa17c04f  include/vcp/diagnostics_session.hpp
676bbbd381a32aecbd4e9b4910708b079317c38893fdba3b2f937617ddf229f3  src/diagnostics_session.cpp
db3ac729c289e5657bbcfd3299816161684040ea58c00ff0374ad11c83fd463a  include/vcp/diagnostics_sources.hpp
e960f95e5b76a163b5ab4c3c2a439568e89bef4aac960b4d16539b743b1982f2  src/diagnostics_sources.cpp
44a78655353fb5357f8b970c037ea3567da1535ffb4c68db1508977bb7825c19  include/vcp/config.hpp
353be3f7e343dae53e111e487d386fca68f0c2304418b5662781c1b65641ef5a  src/config.cpp
578fdceb5ff848df8915dedd07579211d7c2512dd31cd3de369d41636f50aee4  tests/diagnostics_session_tests.cpp
```
