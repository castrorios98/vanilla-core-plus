# FREEBUFF-CORE-047 — Diagnóstico pasivo y automático de GTA

**Issue:** [#52](https://github.com/castrorios98/vanilla-core-plus/issues/52) (con la
actualización del propietario: sin marcador manual ni tecla)
**Rama:** `freebuff/core-047`
**Base:** `freebuff/core-046` `480ca2a96b00c059247f2e33ce6ee3e1e6baeca2`
**Estado:** CANDIDATO PORTABLE ejecutado en host. Sin hooks, sin GTA, sin escrituras,
sin instalación y sin merge.

## 1. Qué cambió respecto al borrador original de #52

El requisito de marcador manual y tecla (F10) **se eliminó**. En el código no existe
ninguna función de marcador, atajo, sondeo de teclado ni bandera «capturar ahora».
El jugador no interviene: el registrador decide solo cuándo abre un incidente y
captura una ventana anterior y posterior con el reloj monotónico del llamante.

El borrador también proponía escritura por bloques en disco. Esta entrega deja la
serialización como texto acotado en memoria (`writeIncidentText`) y **no escribe
archivos**: el consumidor decide el momento y el límite de disco. Así no hay E/S
síncrona por frame y la pérdida de datos es explícita.

## 2. Inventario de fuentes (acreditadas / no disponibles)

| Métrica | Fuente | Clase | Estado |
| --- | --- | --- | --- |
| Frametime por frame | Reloj monotónico + medida del llamante | observado | disponible |
| FPS sostenidos | Derivado de frametime | observado | disponible |
| Cola y latencia de streaming | Contadores ya existentes del proyecto (STREAM-001 / CORE-STREAM-001 con PDH) | observado | solo si el llamante los entrega |
| Memoria de streaming vs presupuesto | MEM-001 + bytes del proceso | inferido | solo con presupuesto > 0 |
| Límites (modelos/texturas denegados) | Contadores del propio adaptador cooperativo | observado | solo si existen |
| Espera de E/S | Medida PDH ya validada fuera de GTA | observado | solo si existe |
| Luces activas vs capacidad | RENDER-001/042 (conteo del pool) | inferido | solo con capacidad > 0 |
| Modelos/texturas/LOD esperados vs disponibles | Enumeración del llamante | inferido | solo con evidencia |
| Offsets, punteros, contadores internos de CStreaming, LOD visual | No acreditados | **no observable** | no se inventan |

El registrador **no** contiene direcciones, offsets ni nombres de estructuras del
juego. Si una fuente no está acreditada, la métrica queda fuera (contador
`unknown_*`) y no genera incidentes. No se declara ninguna causa: un incidente
guarda valores medidos y umbrales, no «esto ocurre porque X».

Referencias de comportamiento público usadas solo como motivación, sin reutilizar
código: SilentPatch (MIT, límite de frames), Framerate Vigilante (estabilidad de
frametime), Proper Streaming y MixSets (streaming/memoria en HDD), OLA y
Project2DFX (límites y luces).

## 3. Detectores

Todos son pasivos y automáticos. El umbral de «sostenido» exige N frames
elegibles consecutivos; una sola muestra nunca dispara un incidente sostenido.

| Detector | Condición | Clase |
| --- | --- | --- |
| `FrametimeSpikes` | ≥ 3 frames ≥ 120 ms dentro de 120 frames | observado |
| `SustainedLowFps` | 30 frames consecutivos por debajo de 24 FPS | observado |
| `StreamingQueuePressure` | cola ≥ 32 durante 30 frames | observado |
| `StreamingStall` | petición más antigua ≥ 200 ms durante 30 frames | observado |
| `MemoryPressure` | bytes ≥ 90 % del presupuesto durante 30 frames | inferido |
| `LimitPressure` | ≥ 1 petición denegada en un paso | observado |
| `IoStall` | espera de E/S ≥ 150 ms durante 30 frames | observado |
| `LightPressure` | luces ≥ 95 % de la capacidad durante 30 frames | inferido |
| `ContentDeficit` | esperado > disponible durante 120 frames | inferido |

`ContentDeficit` es inferido a propósito: los conteos son observados, pero un
modelo ausente no prueba un defecto visible. Un déficit que se resuelve solo
(carga normal) no llega a 120 frames y no genera incidente.

## 4. Control de falsos positivos

| Regla | Efecto |
| --- | --- |
| `FrameContext` (carga, pausa, transición, teleport, cinemática) | El frame queda en la ventana capturada pero no vota; rompe la racha. |
| Calentamiento de 60 frames | La carga inicial no produce incidentes. |
| Histéresis de FPS | Un incidente por episodio; se cierra con 30 frames ≥ 27 FPS. |
| Repetición de picos | Un pico aislado no es incidente (normal en HDD). |
| Cooldown de 5 s por tipo | Las repeticiones se agrupan: `occurrences` sube, no se repite el registro. |
| Ventana de picos | Un pico separado del anterior por más de 120 frames no suma. |
| Presupuesto fijo de 16 incidentes | Al llenarse se conservan los primeros y se cuenta `incidents_dropped`. |
| Fuente ausente | La métrica no dispara y se cuenta como desconocida. |
| Sin captura de pantalla | No hay imagen continua ni escaneo de contenido. |

## 5. Captura automática del contexto

- Historial continuo de 15 buckets de un segundo (conteo, suma, mínimo, máximo,
  primera y última marca).
- Al disparar: se copian los 15 buckets anteriores y las últimas 16 muestras
  crudas (secuencia, tiempo, frametime, contexto, posición si está disponible).
- Después: 15 buckets posteriores mientras el reloj no supere 15 s desde el inicio.
- Si no hay historial suficiente o el presupuesto se agota, `capture_truncated`
  queda en verdadero; nunca se rellena con ceros.
- `advance()` cierra ventanas aunque no lleguen frames (menú de pausa).

Coste en el camino caliente: un `observe()` acotado. Un `summary()` ordena 512
muestras y por eso se llama fuera del frame, no en cada frame.

## 6. Pruebas reales

`tests/game_diagnostics_tests.cpp` — **174 comprobaciones** activas también en
Release (`NDEBUG`), con verificación del arnés.

| Bloque | Qué fija |
| --- | --- |
| D01 | Configuración rechazada (0 FPS, umbrales invertidos, pico ≤ frame, NaN) sin cambiar la vigente. |
| D02 | Calentamiento: ningún incidente inicial. |
| D03 | Un pico aislado no dispara; tres repetidos sí; repetición agrupada; picos lejanos no suman. |
| D04 | FPS bajos: dispara en el frame 30, uno por episodio, recuperación y nuevo episodio tras cooldown. |
| D05 | Pausa, carga, transición, teleport y cinemática no disparan ni acumulan racha. |
| D06 | Streaming sin fuente = desconocido; cola y latencia con fuente disparan; stall corto no. |
| D07 | Memoria: sin presupuesto no hay incidente y se cuenta desconocido; 95 % durante 30 frames dispara. |
| D08 | Denegaciones de límites disparan una vez y agrupan; un reinicio de contadores se rebasa, no se reporta. |
| D09 | E/S sostenida y ocupación de luces; contadores desconocidos sin fuente. |
| D10 | Déficit de contenido persistente dispara como inferido; déficit transitorio e interrumpido no. |
| D11 | Ventana previa de 15 buckets, cola cruda de 16, ventana posterior completa, cierre por `advance()`, truncamiento sin historial y post = 0. |
| D12 | Saturación: 2 incidentes conservados y 1 pérdida contabilizada. |
| D13 | Percentiles p50/p95/p99/máximo, muestras rechazadas y repetición determinista. |
| D14 | Exportación de texto acotada, truncamiento reportado, sin escritura en disco. |
| Huella | Tamaño fijo: 1 952 B por incidente, 35 328 B por registrador. |

| Entorno | Resultado |
| --- | --- |
| WSL Ubuntu 24.04, GCC 13.3, Release, `ctest` completo | **24/24**, 0 fallos |
| WSL Debug, `ctest` completo | **24/24** |
| WSL Release con ASan + UBSan (`-fno-sanitize-recover=all`) | 174/174, sin informes |
| Windows host con clang 23 (MinGW LLVM), Release | 174/174 (solo este objetivo; ver §8) |

El inventario base de `ctest` en Linux de 64 bits era de 23 pruebas; esta entrega
añade `vcp_diagnostics_tests` y no modifica ninguna suite existente.

## 7. Rendimiento (CPU del host, no FPS)

`tests/game_diagnostics_bench.cpp`, 20 000 frames por pasada, 5 repeticiones,
todas las fuentes conocidas:

| Medida | Windows host (clang 23, `-O3`) | WSL (GCC 13.3, Release) |
| --- | --- | --- |
| Coste A (ns por frame) | 23.10 | 17.59 |
| Coste A/A (segunda pasada) | 22.83 | 17.70 |
| Diferencia A/A | −1.17 % | +0.62 % |
| Referencia ingenua (resumen + umbrales cada frame) | 284.96 ns | 974.55 ns |
| Cociente referencia / registrador | 12.3× | 55.4× |
| Memoria fija | 35 328 B + 1 952 B por incidente | igual |

La diferencia A/A cae por debajo o cerca del ruido del reloj: **no se afirma una
mejora de velocidad**. La comparación A/B solo muestra el orden de magnitud del
diseño frente a ordenar y resumir en cada frame. No hay heap, ni hilos, ni E/S.

## 8. Límites y pendientes

- **Sin fuente nativa acreditada** para streaming, memoria, límites, luces o
  contenido: los detectores correspondientes quedan apagados y contados como
  desconocidos. Falta el adaptador que traduzca `CStreaming`/pool reales a
  `FrameObservation`, y exige la puerta pre-GTA.
- **No hay adaptador al ASI**: el registrador no está llamado desde
  `asi_entry.cpp` y ningún módulo lo activa.
- **Sin umbrales en el INI**: la estructura `DiagnosticsConfig` es configurable,
  pero el esquema validado del INI no se tocó en esta tarea. Falta una sección
  nueva con revisión del parser.
- **Sin medición en GTA ni en HDD**: los 23 ns/frame son del host. El
  comportamiento en un disco real no está medido.
- **Sin afirmación de causalidad**: un incidente registra valores y umbrales. No
  dice qué módulo o recurso provocó el frame lento.
- **Series de 64 bits en Linux**: falta la matriz Win32 x86 de MSVC en esta
  máquina. Con clang 23 del host, varias suites previas (`fix001`, `mem001`,
  `limit001`, `render001`, `adapter`, entre otras) no compilan por
  `-Wunused-but-set-global`; el fallo es anterior a este cambio y no se tocó.
  WSL con GCC 13.3 sí compila y ejecuta todo.

## 9. Cumplimiento

Sin hooks, sin GTA, sin instalación, sin escrituras de archivos, sin teclas, sin
captura de pantalla continua, sin merge y sin modificar otros repos. No se
descartaron cambios ajenos.

## 10. SHA-256

```
613a7e10fef611f6acde53033864292dbd954af74b1c1d5c974c9f681e48c5c0  include/vcp/game_diagnostics.hpp
5452ec37db483a410d1a71771286acf39fd405d32bff2e815bbcefc4c3f3b88f  src/game_diagnostics.cpp
92eaa3d84c6ff4cc6a3d5741a86008ea79c50134a264ae3861e1c4cc10844a93  tests/game_diagnostics_tests.cpp
42130c9026682192028e51cbd4899658128d9ef4379c6a401cce59a727d3ff40  tests/game_diagnostics_bench.cpp
```
