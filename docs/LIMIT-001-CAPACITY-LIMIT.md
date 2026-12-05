# LIMIT-001 — primer límite de capacidad verificable y reversible

**Estado:** MECANISMO PORTABLE EJECUTADO E INTEGRADO EN `vcp_core`. No hay todavía un pool concreto del juego elegido, no hay dirección, no hay hook y no se probó en GTA. El ASI nunca lo llama.

## 1. Alcance y límite de lo afirmado

Open Limit Adjuster cambia capacidades fijas de pools del motor. Cambiar una capacidad exige, antes que nada, inventariar: capacidad original, tamaño del elemento, consumidores, asignación y liberación. **No se inventan direcciones, firmas ni capacidades.** Por eso este bloque entrega el mecanismo completo y verificable, con pools **sintéticos**, y deja explícito el punto exacto donde debe entrar el pool real:

> el pool concreto solo puede fijarse cuando su capacidad original y su tamaño de elemento estén verificados en el ejecutable 1.0 US autorizado (puertas 1–5 del protocolo).

Esto no es un ajustador de límites activo; es la pieza que hará falta para uno.

## 2. Mecanismo

| Archivo | Contenido |
| --- | --- |
| `include/vcp/capacity_limit.hpp` | `CapacityLimit`, estados y tipo de asignador inyectable. |
| `src/capacity_limit.cpp` | Configuración, expansión comprobada, reversión exacta. |
| `tests/limit001_tests.cpp` | 13 suites con pool sintético (50 000 elementos × 16 bytes). |
| `CMakeLists.txt` | `src/capacity_limit.cpp` en `vcp_core`; objetivo `vcp_limit001_tests`. |

Reglas:

- **Tamaño comprobado.** `bytes = capacity × element_size` se valida contra desbordamiento antes de asignar; `2^60` elementos × 16 bytes se rechazan (L06, L08).
- **Asignador inyectado.** El módulo no reserva memoria: recibe `bool (*)(bytes, context)`. Un puntero nulo falla cerrado (L12); los tests usan un asignador sintético que registra bytes y contexto.
- **Sin estado parcial.** Si el asignador falla, si faltan bytes disponibles o si el tamaño desborda, la capacidad y los bytes aplicados **no cambian**. Una expansión previa válida sigue aplicada y sigue siendo reversible (L11).
- **Reversión exacta.** `revert()` restaura la capacidad original y su tamaño en bytes; es idempotente y seguro antes de expandir (L09).
- **Sin reducción.** Pedir menos que la capacidad original se rechaza: una contracción no es una expansión reversible de este mecanismo (L07).

## 3. Resultados reales (Release, comprobaciones activas)

Entorno: `g++ 13.3.0` (WSL Ubuntu 24.04), `-O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror`, CMake 3.28.3.

```text
CONFIGURE_EXIT=0  BUILD_EXIT=0
LIMIT-001: ok - 120 checks, 0 failed
RUN_EXIT=0
```

| Suite | Qué fija |
| --- | --- |
| L01 | Capacidad original 50 000 × 16 B = 800 000 B, sin expansión. |
| L02 | Expansión a 100 000: 1 600 000 B, asignador llamado una vez con el tamaño exacto. |
| L03 | Pedir la capacidad original no asigna ni marca expansión. |
| L04 | Fallo del asignador: estado intacto. |
| L05 | 1 599 999 B disponibles → fallo sin llamar al asignador; 1 600 000 exactos → éxito. |
| L06 | Desbordamiento aritmético rechazado sin llamar al asignador. |
| L07 | Capacidad menor que la original → `InvalidRequested`. |
| L08 | Original 0, elemento 0 y producto desbordado → configuración rechazada. |
| L09 | Reversión exacta e idempotente. |
| L10 | Expandir o revertir sin configurar → `NotConfigured`. |
| L11 | Un fallo posterior conserva la expansión anterior y permite revertirla. |
| L12 | Asignador nulo falla cerrado; el contexto del llamador llega intacto. |
| L13 | Rejilla de capacidades × tamaños (4/16/64 B): bytes exactos y bandera de expansión correcta. |

## 4. Límites explícitos

- **No hay pool real.** Ni `CPool` de vehículos, ni de peatones, ni de entidades: sin capacidad y tamaño verificados, fijar uno sería inventar. El bloque entrega el mecanismo, no la ampliación.
- **Sin memoria del juego.** El asignador es sintético; no se comprobó protección de páginas, fragmentación ni el asignador real del motor.
- **Sin Win32 x86.** Solo g++/Linux.
- **No sustituye a OLA.** Cubre un mecanismo de una capacidad; OLA ajusta decenas de límites y también tamaños de arrays y flags.

## 5. Siguiente paso

Elegir el primer pool con evidencia (capacidad original, `sizeof` del elemento y consumidores en el ejecutable autorizado), escribir su perfil como dato versionado y añadir una prueba que compare el perfil con la evidencia antes de permitir cualquier `expand` real.
