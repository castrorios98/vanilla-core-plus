# RENDER-002 — alcance de estado alpha-test con restauración RenderWare

**Estado:** CANDIDATO PORTABLE EJECUTADO E INTEGRADO EN `vcp_core`. No dibuja, no llama a RenderWare, no lee memoria del juego y no está invocado desde el ASI. El backend real es del adaptador acreditado que aún no existe.

## 1. Fuente y licencia

| Dato | Valor |
| --- | --- |
| Repositorio | [`aap/skygfx`](https://github.com/aap/skygfx) |
| Commit de referencia | `926616a3f31deaf0d300b3752383314db28994f0` (2020-06-06, `master`) |
| Licencia | **ninguna detectada** en el repositorio |
| Documentación pública | `dualPass` (“draws almost all transparent geometry in two passes to reduce alpha bugs”) y la explicación del alpha test de PS2: los píxeles por encima del valor de referencia escriben color y profundidad; los de debajo escriben solo color |

**Reutilización:** ninguna, ni siquiera parcial. Sin licencia no hay derecho de incorporación; la implementación es independiente y parte solo de la descripción pública del comportamiento.

## 2. Funcionalidad elegida

El **alpha test en dos pasadas con restauración exacta de estado**. Es ligero (no añade shaders, post-proceso ni efectos), conserva la estética vanilla y ataca un problema real de geometría transparente: el PC dibuja una sola pasada y produce artefactos de alfa.

Partición exacta de la geometría:

| Pasada | Alpha | Profundidad |
| --- | --- | --- |
| A | `>= reference` | escribe |
| B | `< reference` | no escribe |

Así ningún píxel del borde se dibuja dos veces (a diferencia de `>` y `<=`).

## 3. Disciplina de estado

- **Lista permitida (6 estados 3D):** función y referencia de alpha test, Z-write, función de Z-test, culling y filtro de textura. Se capturan al iniciar y se restauran exactamente.
- **Lista denegada (HUD/2D):** blending, scissor, viewport y alfa de vértice 2D. El scope **no puede** leerlos, escribirlos ni restaurarlos; por construcción no puede tocar el HUD, el radar ni el GPS, que dependen de blending y scissor.
- **Restauración exacta:** si el llamador cambia un estado dentro del alcance, se restaura el valor capturado, no el preset.
- **Sin estado parcial:** si falla una lectura, no se escribe nada. Si falla una escritura del preset, se revierten las ya aplicadas. Si falla la segunda pasada, se restaura todo el alcance.
- **Ciclo de vida:** el destructor restaura si el alcance sigue activo; `restore()` es idempotente y no hay doble captura.

Los valores son enteros abstractos. **No se inventan constantes numéricas de RenderWare**: el mapeo a `RwRenderStateSet/Get` corresponde al adaptador acreditado.

## 4. Pruebas reales (Release, comprobaciones activas)

Entorno: `g++ 13.3.0` (WSL Ubuntu 24.04), `-O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror`, CMake 3.28.3.

```text
CONFIGURE_EXIT=0  BUILD_EXIT=0
RENDER-002: ok - 3092 checks, 0 failed
RUN_EXIT=0
```

| Suite | Qué fija |
| --- | --- |
| S01 | Rechazo de listas vacías, duplicadas, demasiado largas y de los cuatro estados de HUD; los seis estados 3D son configurables. |
| S02 | Captura exacta, preset de primera pasada, restauración tras una mutación externa, idempotencia. |
| S03 | Segunda pasada: alpha estricto `< reference` y sin escritura de profundidad; restauración posterior. |
| S04 | Fallo de lectura: cero escrituras y estado intacto. |
| S05 | Fallo de escritura en el preset: reversión completa. |
| S06 | HUD: blending, scissor, viewport y alfa 2D conservan valor y **cero escrituras**. |
| S07 | Ciclo de vida, destructor y rechazo de doble captura. |
| S08 | 1000 ciclos completos: estado final idéntico al inicial. |

## 5. Límites explícitos

- **Sin RenderWare real.** El backend es un mock; no se comprobó la semántica exacta de `RwRenderStateSet/Get` ni el orden con el pipeline de D3D8.
- **No hay dibujo ni medición visual.** No se validó el resultado contra capturas ni en GTA; la partición de alfa es correcta en el modelo, no comprobada en pantalla.
- **Coste de dos pasadas** para geometría alpha: no medido; duplica draw calls de esa geometría, aunque no añade shaders ni memoria.
- **HUD/radar/GPS:** la exclusión es por lista denegada y pruebas unitarias; la coexistencia real con el pase 2D solo puede probarse en el juego.
- **Sin licencia upstream**, así que no hay atribución de código; solo referencia de comportamiento.

## 6. Siguiente paso

Adaptador con `RwRenderStateGet/Set` acreditados, un presupuesto de dos pasadas medido por frame y comparación A/B de artefactos de alfa con la estética original, antes de cualquier activación.
