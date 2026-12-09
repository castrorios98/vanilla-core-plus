# FREEBUFF-CORE-046 — Prevención portable de conflictos entre mods

**Issue:** [#51](https://github.com/castrorios98/vanilla-core-plus/issues/51)
**Rama:** `freebuff/core-046`
**Base:** `freebuff/core-042` `bbbdab7a987bed7a4f84063a1ed745efd1f9b4a2` (la punta más reciente al empezar)
**Worktree:** `build/wt-046` (limpio, creado desde `bbbdab7`)

## 1. Alcance real

`include/vcp/compat_guard.hpp` y `src/compat_guard.cpp` implementan **contratos de host
cooperativo**. No instalan hooks, no leen memoria del juego, no escriben nada y el ASI no
los llama. Todo se ejerce con proveedores simulados en la suite.

Capacidades reales no acreditadas quedan **OFF**: sin manifiesto, sin consentimiento
explícito o sin la capacidad declarada, la funcionalidad no se activa. No se inventó
ningún manifiesto ni evento nativo; el llamante empuja observaciones, intenciones y
resultados.

Se reutiliza `vcp::Consent` de CORE-041 (`include/vcp/coop_handoff.hpp`). No se duplicó
la infraestructura de interop ni se tocó su suite.

## 2. Bloques

### Bloque 1 — Autoridad compartida

- **Observación, intención y escritura separadas.** `observe()` adopta el valor del mundo
  como base; `intend()` registra lo que un mod quiere; `evaluate()` devuelve el valor a
  escribir; `conclude()` recibe el resultado. Ninguna función escribe.
- **Autoridad por propiedad.** `PropertySpec::owner_mod` decide quién puede escribir. Un
  mod distinto recibe `Denied`. Una propiedad sin dueño admite a cualquier cooperativo,
  pero una segunda intención con **valor distinto** se rechaza (gana la primera, de forma
  determinista).
- **Consentimiento, identidad y época revalidados** en `intend()` **y otra vez** en
  `evaluate()`. Retirar el consentimiento entre ambos pasos invalida la escritura.
- `withdraw()` solo acepta al mod que registró la intención.

### Bloque 2 — Protección durante la partida

- **Suspensión selectiva.** Un cambio externo detectado en `observe()` suspende **solo**
  esa propiedad (`SuspendReason::External`). Las demás siguen operativas.
- **Sin ciclos de escritura.** El guard no reimpone el valor: queda suspendido hasta que
  llegue evidencia explícita por `resume()`. Un temporizador nunca reactiva.
- **Incertidumbre sin reintentos.** `conclude(Unknown)` **no** marca `Applied`: borra la
  base, borra la autoría de la revisión y suspende. No hay camino de reintento desde ahí.
  `conclude(Failed)` consume presupuesto y suspende igual.
- **Presupuesto saturante por propiedad** que incluye fallos e incertidumbre. Al llegar a
  cero el estado es `Exhausted`; `resume()` concede **un** intento, no el presupuesto entero.
- **Restauración solo con autoría acreditada.** `restore()` exige
  `authorship_accredited` **y** una revisión atribuible (`revision != 0`,
  `revision_accredited`). Si no, se abstiene (`Suspended`) aunque el valor coincida: la
  igualdad de valor no detecta ABA ni prueba propiedad. La restauración se ofrece como
  escritura (`Apply`) y debe confirmarse con `conclude()`.
- **Cambio de época.** `beginEpoch()` invalida base, revisión y evidencia anterior, y
  descarta intenciones viejas. El presupuesto gastado **no** se recupera: una época nueva
  no es licencia para reintentar.
- **Retirar una intención** no borra la suspensión ni el presupuesto.

### Bloque 3 — Compatibilidad preventiva

`FeatureGate::evaluate()` evalúa **una funcionalidad** contra la tabla de proveedores:

| Situación | Resultado |
| --- | --- |
| Sin manifiesto (`provider_mod == 0`) | `Disabled` / `NoManifest` |
| Proveedor ausente o desconocido | `Disabled` / `NoProvider` |
| Consentimiento no explícito | `Disabled` / `ConsentUnknown` |
| Falta una capacidad requerida | `Disabled` / `MissingCapability` |
| Conflicto declarado con otro proveedor | `Disabled` / `ConfirmedConflict` |
| Dependencia opcional ausente | `Isolated` / `OptionalMissing` (la principal sigue) |
| Dependencia opcional sin consentimiento | `Isolated` / `OptionalIncompatible` |
| Todo acreditado | `Enabled` |

La desactivación es por funcionalidad: el conflicto declarado apaga esa entrada y deja
las demás encendidas. Un externo desconocido **no** se trata como incompatible
confirmado. No se infiere compatibilidad por nombre de archivo ni por ausencia de
evidencia. Cada evaluación es determinista y no asigna memoria.

## 3. Defectos de las revisiones #48–50 y cómo se resolvieron

| Observación de la revisión | Resolución en el código |
| --- | --- |
| Revalidar consentimiento y autoridad al evaluar y antes de aplicar | `writableBy()` se llama en `intend()` y en `evaluate()` |
| Generación de proveedor ≠ recencia global | Época explícita; la generación no sustituye la secuencia |
| Restauración por igualdad de valor no detecta ABA | `restore()` exige revisión atribuible; probado con ABA |
| `Write` exige resultado confirmado | `Applied` solo desde `conclude(Success)` |
| No atribuir escritura cuando `cur == target` | `evaluate()` devuelve `Unchanged`, no escribe |
| Invalidar base/huella al cambiar época | `beginEpoch()` limpia base, revisión y autoría |
| Evitar reimposición repetida ante escritor externo | Suspensión con evidencia explícita, sin temporizador |
| Definir capacidad total y reentrada | 64 propiedades, 32 funcionalidades, 8 proveedores, 8 consentimientos; sin reentrada |
| `Withdraw` valida identidad | `withdraw()` exige el mismo `intent_mod` |
| `UNCERTAIN` no cae al camino Write | `conclude(Unknown)` suspende y no marca base |
| Conservar base durante escrituras propias sucesivas | El base se conserva hasta un resultado incierto |
| Comprobar valor y revisión actuales | `evaluate()` revalida base y estado |
| Nueva intención no prueba resolución externa | `intend()` devuelve `Suspended` |
| Presupuesto incluye fallos e incertidumbre, saturante | `budget` se descuenta en `evaluate()`, antes de escribir |
| Retirar intención no borra suspensión ni presupuesto | `withdraw()` conserva ambos |
| Desactivar con revocación y recursos pendientes | `Consent` retirado bloquea la escritura; la intención no se aplica |
| Diagnóstico determinista y saturación explícita | `State`, `SuspendReason` y contadores `events/writes/refusals` |
| No afirmar `O(R)` sin medición | Coste medido abajo: `O(F·P)` por evaluación, valores reales |
| Evitar TOCTOU al activar | La decisión se toma sobre la tabla vigente en la llamada |

## 4. Pruebas

`tests/compat_guard_tests.cpp` — **127 comprobaciones**, todas host:

- Autoridad: configuración inválida, presupuesto cero, sin época, sin consentimiento,
  dueño distinto, propiedad sin dueño, contradicción, `withdraw` de otro mod.
- Revocación: consentimiento retirado entre intención y evaluación, denegado, restaurado.
- Fallo e incertidumbre: `Failed`, `Uncertain`, sin base tras incertidumbre, sin reintento,
  saturación del presupuesto, un intento por evidencia.
- Cambio externo, suspensión selectiva, ABA, restauración sin autoría y con autoría.
- Época: base invalidada, intención descartada, reevaluación desde cero.
- Funcionalidades: sin manifiesto, sin proveedor, capacidad faltante, consentimiento
  desconocido/denegado, conflicto declarado, dependencia opcional ausente e incompatible,
  proveedor retirado (sin estado obsoleto), proveedor desconocido ≠ conflicto.

Fixtures simuladas de conflicto, revocación, ABA, fallo/incertidumbre, cambio de época,
carga tardía, ausencia, saturación y aislamiento: cubiertas en la suite.

## 5. Resultados reales

| Entorno | Resultado |
| --- | --- |
| WSL Release (GCC) | `vcp_compat_guard_tests` 127/127 |
| WSL Debug | 127/127 |
| WSL ASan + UBSan (`-fno-sanitize-recover=all`) | 127/127, sin informes |
| Windows x86 Release (MSVC, `-A Win32`) | 127/127 |
| Windows x86 Debug | 127/127 |
| RENDER-001 (Release, Debug, x86) | **388/388**, API intacta |
| `ctest` x86 Release | **35/37**; fallan `vcp_hook_ownership_host` y `vcp_traffic_passive_host` |

Los dos fallos de `ctest` son los ya registrados en CORE-041 sobre la base y no se
tocaron. No se ocultaron ni se excluyeron.

## 6. Rendimiento (CPU del host, no FPS)

`tests/compat_guard_bench.cpp`, 32 propiedades y 500 rondas (y 64/200):

| Medida | Valor |
| --- | --- |
| Ciclo completo por propiedad (intención + evaluación + confirmación) | 6.0–7.1 ns |
| Evaluación de funcionalidad (32 funcionalidades × 8 proveedores) | 10.1–10.8 ns |
| Sondeo ingenuo por propiedad y ronda (A) | 1.8–2.7 ns, siempre |
| Trabajo en reposo (B) | 0 eventos, 0 llamadas; `idle_events_delta = 0` |
| `sizeof(CompatGuard)` | 2 160 B |
| `sizeof(FeatureGate)` | 8 B |

A/B: el enfoque ingenuo revisa 64 propiedades cada ronda (≈115 ns por ronda a 1.8 ns)
aunque nada cambie; el guard event-driven no hace trabajo en reposo y gasta ~7 ns solo
cuando hay un cambio real. No hay heap, ni hilos, ni polling propio. Cero asignaciones.

## 7. Límites y pendientes

- Solo vale para mods **cooperativos**. Un tercero no cooperativo se detecta por valor,
  pero no se puede impedir ni atribuir con estos contratos.
- La detección externa exige que el llamante entregue observaciones; el guard no sondea.
  Sin esa fuente, la suspensión no ocurre.
- `restore()` sin contrato de revisión atribuible se abstiene por diseño: no hay
  restauración "por valor" en este entrega.
- No hay adaptador de dibujo, ni integración con el ASI, ni lectura real de propiedades.
- La época y el presupuesto son políticas del llamante; no se validan contra reloj real.
- Falta medir con un número real de propiedades del juego: los valores son de tabla
  simulada.

## 8. Cumplimiento

Sin hooks, sin GTA, sin instalación, sin merge, sin otros repos, sin infraestructura
adicional. No se descartaron cambios ajenos: el checkout principal quedó intacto y el
trabajo se hizo en `build/wt-046` desde `bbbdab7`.

## 9. SHA-256

```
d44ce6fadd55e0e69a17fc9a87d537f2ac8cd3b4a024d5ac0598a02ff928641b  include/vcp/compat_guard.hpp
8b1952188acb3fb47d28e618778b830b749a9b42c15125b19349a1b37c9a0128  src/compat_guard.cpp
ac8c67e9f0160b51d7885be5141308e7a3d10ad212fb1c93aa2f487f08c88660  tests/compat_guard_tests.cpp
82dc63d6581bfb543820962ea28d950178e83efdcc0dcd052549d6af6bd1b28a  tests/compat_guard_bench.cpp
```

El propio informe no lleva su hash (autoreferencia).
