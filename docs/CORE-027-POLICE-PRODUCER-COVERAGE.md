# CORE-027 — delta de cobertura del productor Police (documentación)

**Estado:** DOCUMENTO DE EVIDENCIA Y BLOQUEO. No añade pruebas, no modifica CORE-026, no implementa productor, no instala hooks y no infiere autoridad de tarea.

## 1. Alcance y fuentes fijadas

| Fuente | Revisión | Qué aporta aquí |
| --- | --- | --- |
| `vanilla-police-ai` [`docs/FREEBUFF-POLICE-001.md`](https://github.com/castrorios98/vanilla-police-ai/blob/8c5a08467586aeb603d2915032bfdd6c20473050/docs/FREEBUFF-POLICE-001.md) | `8c5a084` | Evidencia nativa de pools, generación de 7 bits, `CreateAtRef`, vínculo conductor y ausencia de autoridad. |
| gta-reversed | `7beed6d04dc4a113dcce06e096c1d432882896de` | Líneas citadas por el informe Police. |
| plugin-sdk (juicermv) | `3aee1bfbfac78252cd4e64da59a6a811a2b9ada1` | Divergencia de `CreateAtRef`. |
| Core [`docs/CORE-026-INDEPENDENT-IDENTITY-TESTS.md`](CORE-026-INDEPENDENT-IDENTITY-TESTS.md) | rama `freebuff/core-026`, `aa253f1` | Contrato de identidad/lote y su modelo de referencia. |
| Core [#15](https://github.com/castrorios98/vanilla-core-plus/issues/15) | abierto | Proveedor pasivo de identidad y autoridad: sigue bloqueado. |

**CORE-026 sigue pendiente como issue** y su rama no se toca. Este documento no repite sus fixtures ni su modelo: solo contrasta lo que ya cubren con lo que la evidencia nativa exige del productor.

## 2. Qué cubre ya CORE-026 (no se repite)

CORE-026 entrega 1053 comprobaciones y 8 controles de mutación sobre un **modelo de referencia independiente**, no sobre el motor:

| Suite | Regla del modelo | Chequeos |
| --- | --- | ---: |
| T02 | Cambio de conductor sin reemplazar el vehículo | 27 |
| T03 | Borrado y reutilización del slot con ABA de 7 bits (periodo 126, 127 reservado) | 280 |
| T04 | Conductor ausente frente a desconocido | 21 |
| T07 | Eventos faltantes dentro de un lote | 19 |
| T08 | Agotamiento de secuencia y generación | 528 |
| T09 | Reconexión con eventos antiguos | 25 |
| T10 | Revocación al perder continuidad | 48 |

Lo que eso significa: el contrato del consumidor está probado y es capaz de fallar. Lo que **no** significa: que un productor nativo pueda satisfacerlo. Ninguna suite recibe bytes, punteros ni eventos del juego.

## 3. Delta por ruta nativa

Las tres rutas que pidió el encargo, más dos que la evidencia Police obliga a separar:

### A. Alta en referencia fija (`CreateAtRef`)

| Hecho nativo | Evidencia |
| --- | --- |
| gta-reversed **asigna** la generación desde el handle SCM: `Ref = ref & 0x7F` | [`Pool.h:231-241`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Core/Pool.h#L231-L241) |
| plugin-sdk **incrementa** el id de slot: `++nId` | [`CPool.h:148-155`](https://github.com/juicermv/plugin-sdk/blob/3aee1bfbfac78252cd4e64da59a6a811a2b9ada1/plugin_sa/game_sa/CPool.h#L148-L155) |

**Cobertura #26:** ninguna. T03 genera altas y bajas con una generación inyectada por el modelo; no modela un handle de script que fija la generación, ni la divergencia entre implementaciones.

**Delta concreto:** el productor debe declarar qué interpretación usa por build y **no** derivar la generación del byte bajo nativo. Con `CreateAtRef`, `Ref` puede quedar en 0 y no es monótono respecto a `New()`. La obligación es del productor; el fixture no puede detectarla porque ambas variantes son válidas para el modelo.

### B. Construcción abortada

| Hecho nativo | Evidencia |
| --- | --- |
| `operator new` marca el slot y avanza `Ref`; el constructor corre **después** | [`Ped.cpp:363-365`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Entity/Ped/Ped.cpp#L363-L365), [`Pool.h:201-226`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Core/Pool.h#L201-L226) |
| `operator delete` libera el slot | [`Ped.cpp:374-379`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Entity/Ped/Ped.cpp#L374-L379) |

Si el constructor termina de forma anómala, C++ ejecuta el `delete` correspondiente: el slot se libera, la generación **ya avanzó** y nunca existió un objeto utilizable. POLICE-015 ya advertía que "la salida de un constructor base no certifica que el derivado esté listo".

**Cobertura #26:** parcial e insuficiente. T07 detectaría el hueco como `IncompleteBatch`, pero no puede distinguir "construcción abortada" de "evento perdido". T03 asume pares alta/baja con objeto válido.

**Delta concreto:** el productor debe emitir la baja del slot abortado (o un evento explícito `Abort`) y el consumidor debe tener un motivo distinto de `IncompleteBatch`. Es un cambio de contrato, no de fixture: añadir un caso al modelo sin esa señal solo duplicaría T07.

### C. Reciclado del slot

| Hecho nativo | Evidencia |
| --- | --- |
| La generación es de 7 bits y se repite cada 128 reutilizaciones; `New()` produce `1..127,0,1..` | [`Pool.h:29-36`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Core/Pool.h#L29-L36), [`201-226`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Core/Pool.h#L201-L226) |
| `Delete` libera el slot y **conserva** `Ref` | [`Pool.h:260-272`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Core/Pool.h#L260-L272) |

**Cobertura #26:** T03 recorre un periodo completo y demuestra ABA con 126 valores (127 reservado). El modelo es correcto como contrato, pero **no coincide con el espacio nativo**, que tiene 128 valores y ningún reservado.

**Delta concreto:** el productor debe mapear el valor nativo al espacio del contrato y decidir explícitamente qué hace con 0 y 127. El fixture no puede detectar un mapeo incorrecto porque solo ve el espacio del contrato.

### D. Enlace de conductor

| Hecho nativo | Evidencia |
| --- | --- |
| `SetDriver` escribe solo `vehicle->m_pDriver`; no toca `CPed::m_pVehicle` ni `bInVehicle` | [`Vehicle.cpp:1433-1437`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Entity/Vehicle/Vehicle.cpp#L1433-L1437) |
| Hay escritores independientes del lado ped (roadblocks, tarea de conducción, replay) | [`RoadBlocks.cpp:394`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/RoadBlocks.cpp#L394), [`TaskSimpleCarDrive.cpp:28`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Tasks/TaskTypes/TaskSimpleCarDrive.cpp#L28) |

**Cobertura #26:** T02 cubre el cambio de conductor; T04 cubre ausente frente a desconocido. Ambos asumen **un** enlace autoritativo.

**Delta concreto:** el productor debe declarar de qué lado lee el conductor y tratar la discrepancia entre lados como estado ambiguo. Sin eso, T02 puede pasar con un productor que informa un vínculo que el motor no sostiene.

### E. Autoridad de tarea

**Cobertura #26:** T01/T11 modelan veto de misión/script y rechazo por defecto.

**Delta:** ninguno de fixtures. La evidencia Police confirma que **no existe campo nativo de concesión**; `MissionCleanup` falla en silencio al llenarse ([`MissionCleanup.cpp:40-49`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/MissionCleanup.cpp#L40-L49)) y `FindFree` no está reconstruido. Por eso el bloqueo de #15 se mantiene: no se puede inferir autoridad de identidad, procedencia ni ausencia de misión.

## 4. Cobertura del productor, señal por señal

| Señal requerida | Quién la produce | Estado verificado | Delta respecto a CORE-026 |
| --- | --- | --- | --- |
| Época / frontera de reinicio | Host Core (#15) | No existe productor autorizado; CORE-016 es canal Traffic/Core | Fuera del alcance de #26 |
| Ciclo y tiempo de juego | Host Core | ABI v1.1 emite `{site, epoch, sequence}`, no tiempo de juego | #26 usa `cycle` inyectado |
| Pool, slot, tipo | Observador de pools | Legible en principio; layout no verificado | #26 usa slot lógico |
| Generación 64 bits | Productor | **Imposible con el byte nativo de 7 bits**; hay que calcularla | #26 la asume dada |
| Alta / baja / aborto / reset de pool | Productor (hooks o publicador) | No existe sin hooks nuevos | #26 asume eventos completos |
| Conductor actual | Observador | Campo legible, enlace asimétrico | #26 asume enlace único |
| Autoridad exclusiva de tarea | Árbitro (#15) | **No existe señal nativa** | #26 solo modela el veto |

## 5. Bloqueo verificable

La cobertura de CORE-026 es de **consumidor**, no de productor. Las tres rutas nativas que faltan (alta fija, construcción abortada, reciclado real de 128) no se cierran con más fixtures: se cierran con un productor que observe `CPed::operator new/delete` y `CVehicle::operator new/delete`, calcule generación de 64 bits y declare su interpretación de `CreateAtRef` por build.

Responsable: `vanilla-core-plus` #15 (host), no Police AI. Mientras no exista, Police debe recibir `Vanilla`.

## 6. Qué no se hizo

- No se añadieron fixtures ni se modificó `tests/core026/**`; CORE-026 sigue como estaba en `aa253f1`.
- No se duplicó ni se reabrió #26; su issue continúa abierto.
- No se ejecutó GTA, no se instalaron hooks, no se usó Codex ni Actions, no se fusionó a `main`.
- No se atribuyó autoridad a ningún dato de identidad.

## 7. Verificación de este documento

Lectura directa, en esta rama, de `docs/CORE-026-INDEPENDENT-IDENTITY-TESTS.md` (conteos de suites y totales) y del informe Police en el commit `8c5a084`; contraste línea a línea contra las revisiones fijadas de gta-reversed `7beed6d` y plugin-sdk `3aee1bf`. Documento sin código nuevo: no hay pruebas que ejecutar y no se declara ninguna.
