# CORE-026 — Pruebas independientes de identidad e integridad (2026-12-05)

**Estado:** PRUEBAS PORTABLES EJECUTADAS Y APROBADAS. No es admisión nativa, no valida CORE-025 y no autoriza ninguna acción en GTA.

**Alcance:** suite de regresión autocontenida en C++17 para la coordinación entre Vanilla Core Plus, Police AI y Traffic AI. No modifica producción, no incluye cabeceras de producción, no enlaza el ASI y no asume acceso al prototipo CORE-025, que seguía sin publicarse al escribir esto.

## Archivos añadidos

| Archivo | Contenido |
|---|---|
| `tests/core026/core_026_contract.hpp` | Tipos del contrato y la interfaz `CoordinationPort`. Sin código de producción. |
| `tests/core026/core_026_reference_port.hpp` | Implementación de referencia independiente, *fail-closed* por defecto, con inyección de fallos (`Faults`) para los controles de mutación. |
| `tests/core026/core_026_tests.cpp` | 12 suites, macro `VCP_CK` activa en Release, controles de mutación. |
| `tests/core026/run_local.sh` | Compilación y ejecución local (Release y Debug). |
| `CMakeLists.txt` | Objetivo opcional `vcp_core026_identity_tests` dentro de `BUILD_TESTING`. |

Ninguna de estas pruebas se enlaza en `vcp_core` ni en `VanillaCorePlus`.

## Mapeo requisito → suite

| # | Requisito | Suite | Chequeos |
|---|---|---|---|
| — | Comprobaciones activas con `NDEBUG` | T00 | 3 |
| 1 | Identificación de un conductor válido | T01 | 32 |
| 2 | Cambio de conductor sin reemplazar el vehículo | T02 | 27 |
| 3 | Eliminación y reutilización del slot del conductor | T03 | 280 |
| 4 | Conductor ausente frente a conductor desconocido | T04 | 21 |
| 5 | Identificadores de lote incorrectos | T05 | 20 |
| 6 | Eventos duplicados dentro de un lote | T06 | 21 |
| 7 | Eventos faltantes | T07 | 19 |
| 8 | Agotamiento de contadores de secuencia y generación | T08 | 528 |
| 9 | Reconexión de un productor con eventos antiguos | T09 | 25 |
| 10 | Revocación al perder la continuidad de información | T10 | 48 |
| — | Toda condición desconocida rechaza | T11 | 29 |

Total: **1053 comprobaciones**.

## Reglas del contrato que fijan las pruebas

- **Identidad compuesta.** Una clave de actor es `{recurso, slot, generación, epoch, subject}`. El slot solo nunca identifica a nadie. El `epoch` y la `generación` los aporta el proveedor, nunca el consumidor.
- **Generación de 7 bits.** El `Ref` del motor se modela con periodo 126 (1..126, 127 reservado). T03 recorre un periodo completo y demuestra ABA: la generación se repite, la identidad no, porque el `epoch` de vida es distinto y la clave anterior queda `StaleIdentity` / `Revoked`.
- **Tres estados de presencia.** `Present`, `Absent`, `Unknown`. Ausente es un hecho probado (la entidad existe, el conductor no); desconocido es falta de información. Ambos rechazan, pero con códigos distintos y comprobados como distintos.
- **Nada se autoriza con el lote a medias.** Los eventos se aceptan en un búfer y solo `commit_batch` publica. Un lote con duplicado, hueco o recuento incompleto no avanza `committed_sequence`.
- **Agotamiento antes de dar la vuelta.** `UINT64_MAX` está reservado. Un lote que terminaría en el valor reservado se rechaza con `SequenceExhausted`; un slot que supera `kMaxGenerationWraps` (3) vueltas se retira con `GenerationExhausted` y no vuelve a emitir handle.
- **Reconexión honesta únicamente.** Un productor que reclama una posición anterior recibe `Replay`; uno que reclama eventos que nadie recibió recibe `IncompleteBatch`.
- **Revocación total.** `invalidate_continuity` revoca todos los claims emitidos, cierra el lote abierto y bloquea admisión, identificación y reconexión. El epoch perdido no se recupera: `rebind` exige uno estrictamente mayor.
- **Veto positivo.** Asociación de misión o script (`mission_veto` / `script_veto`) devuelve `Denied`; su ausencia no concede autoridad.

## Resultados reales de ejecución

Compilador: `g++ (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0`, ejecutado en WSL sobre este equipo.
Banderas: `-std=c++17 -Wall -Wextra -Wpedantic -Werror` (las mismas que `vcp_enable_warnings` en GCC).

Release (`-O2 -DNDEBUG`):

```
CORE-026 - independent identity and integrity tests (C++17)
build: NDEBUG defined (Release-style)

reference model (independent fail-closed restatement)
  T00 harness self-test (checks active under NDEBUG)           3 checks, 0 failed
  T01 valid driver identification                             32 checks, 0 failed
  T02 driver change without replacing the vehicle             27 checks, 0 failed
  T03 driver slot deletion and reuse (7-bit ABA)             280 checks, 0 failed
  T04 absent driver versus unknown driver                     21 checks, 0 failed
  T05 wrong batch identifiers                                 20 checks, 0 failed
  T06 duplicate events inside a batch                         21 checks, 0 failed
  T07 missing events in a batch                               19 checks, 0 failed
  T08 sequence and generation exhaustion                     528 checks, 0 failed
  T09 producer reconnect with old events                      25 checks, 0 failed
  T10 revocation on lost information continuity               48 checks, 0 failed
  T11 unknown conditions fail closed                          29 checks, 0 failed
  reference ok: 1053 checks

mutation controls (each mutant must be caught)
  ignore_generation    caught by T03 (4 failed checks)
  ignore_presence      caught by T04 (2 failed checks)
  ignore_batch_id      caught by T05 (1 failed checks)
  accept_duplicates    caught by T06 T09 (5 failed checks)
  skip_revoke          caught by T10 (1 failed checks)
  wrap_sequence        caught by T08 (1 failed checks)
  accept_replay        caught by T09 (7 failed checks)
  ignore_veto          caught by T01 (5 failed checks)

CORE-026: ok - 1053 checks, 0 failed, 8 mutants caught
```

Debug (`-O0 -g`, sin `NDEBUG`): mismo resultado, `1053 checks, 0 failed, 8 mutants caught`, exit 0.
Códigos de salida: `BUILD_RELEASE_EXIT=0`, `BUILD_DEBUG_EXIT=0`, `RUN_RELEASE_EXIT=0`, `RUN_DEBUG_EXIT=0`.

## Por qué las comprobaciones no pueden quedar inactivas

1. `VCP_CK` incrementa un contador e imprime en fallo. No usa `assert`, así que `NDEBUG` no la elimina.
2. **T00** comprueba en tiempo de ejecución, y en el mismo binario, que una condición falsa se cuenta exactamente una vez. Si la macro se hubiera compilado fuera, T00 fallaría y el binario devolvería 1.
3. Los **controles de mutación** ejecutan las mismas suites contra ocho variantes que rompen una regla cada una. El runner exige que cada mutante sea detectado; un mutante que sobrevive hace fallar el programa. Una suite que dejara de comprobar algo se delata en Release igual que en Debug.

## Cómo ejecutar

```bash
g++ -std=c++17 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror \
    tests/core026/core_026_tests.cpp -o core026 && ./core026
```

Con CMake, dentro de `BUILD_TESTING`: objetivo `vcp_core026_identity_tests` y test `vcp_core026_identity_tests`.

## Limitaciones (explícitas)

- **No valida CORE-025.** El prototipo no estaba publicado. Las pruebas definen el contrato y lo ejercen contra un modelo de referencia independiente; no son conformidad de ninguna implementación real.
- **No hay evidencia Win32 x86.** Solo se compiló y ejecutó con g++ en Linux (CMake 3.x + CTest verificados). MSVC `/W4 /WX /permissive-` no se ha ejecutado y la compilación Win32 x86 queda pendiente.
- **No hay prueba nativa ni GTA.** Sin hooks, sin memoria del juego, sin ASI, sin offsets verificados. El modelo de 7 bits se apoya en la auditoría CORE-019/020, no en bytes del binario instalado.
- **El sujeto de prueba es un modelo, no producción.** Que el modelo cumpla el contrato demuestra que las pruebas son capaces de fallar y qué exige el contrato; no demuestra que el Core real lo cumpla.
- **Un productor real puede necesitar campos extra** (por ejemplo digest de cadena, cobertura por sitio) que aquí solo se representan mediante `authority_epoch` y el `session`.

## Recomendaciones para CORE-025

1. Publicar el prototipo detrás de la misma interfaz `CoordinationPort` (o un adaptador trivial) y añadir su `PortFactory` a `kSuites`: las 12 suites se reutilizan sin reescribirlas.
2. Mantener los controles de mutación: son la única prueba de que las comprobaciones siguen activas en Release cuando alguien refactorice la macro.
3. No sustituir la identidad compuesta por `slot + Ref`. T03 demuestra ABA con el periodo real de 7 bits.
4. Conservar la separación `Absent` / `Unknown`: colapsarlas elimina la única señal que distingue "no hay conductor" de "no sé quién conduce".
5. Si se adopta una comparación modular para envolver contadores, debe seguir rechazando los valores reservados antes de la vuelta; `wrap_sequence` es exactamente el mutante que T08 detecta.
6. Requerir Win32 x86 Debug y Release del mismo artefacto antes de cualquier puerta pre-GTA.

## Restricciones respetadas

Sin GitHub Actions, sin Codex, sin hooks nuevos, sin GTA, sin fusionar a `main`, sin solicitar credenciales. Solo se añadieron pruebas, su documento y un objetivo de test opcional.
