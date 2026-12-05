# VIGIL-001 — pacer de frame preciso (30 FPS)

**Estado:** ejecutado e integrado en `vcp_core` y en el parser `[FrameRate]`. No duerme, no mide el reloj y no está enganchado al juego.

## 1. Origen de la corrección

SilentPatch incluye correcciones del frame limiter y el encargo nombra la precisión del limitador como primera candidata. **No se ha podido contrastar en esta sesión la lista exacta de cambios ni el valor constante de la corrección**, así que el módulo implementa un mecanismo propio y no atribuye detalles al mod:

- el presupuesto sale de un objetivo explícito (30 FPS por referencia),
- el peso pendiente se reparte entre una fase de espera y una fase de giro corto,
- el sobrepaso observado de las esperas anteriores se aprende con una media exponencial y se resta del siguiente frame.

## 2. Modelo

```text
presupuesto  = 1000 / target_fps          (33.333 ms a 30 FPS)
pendiente    = presupuesto - transcurrido
corrección   = min(media_sobrepaso, máximo_configurado, pendiente)
disponible   = pendiente - corrección
giro         = min(spin_configurado, disponible)
espera       = disponible - giro
```

- A 30 FPS sin sobrepaso: `espera + giro = pendiente` exactamente. El comportamiento de referencia no se altera.
- Si el frame ya consumió el presupuesto: `BehindBudget`, sin espera negativa.
- Un `transcurrido` no finito se rechaza (`NotFinite`); no se genera una espera con una muestra corrupta.
- La corrección nunca supera el pendiente: con 1.3 ms restantes y 12 ms aprendidos, se restan 1.3 ms y no se pide espera.

## 3. Configuración

| Clave (`[FrameRate]`) | Predeterminado | Rango |
| --- | --- | --- |
| `PacingSpinMillis` | 1.5 | 0–5 |
| `PacingCorrectionMillis` | 12 | 0–20 |

Se validan con el mismo `FramePacer::configure` que usa el módulo, así que un valor que el parser acepte siempre es configurable.

## 4. Pruebas reales (Release)

```text
VIGIL-001: ok - 99 checks, 0 failed
```

| Suite | Qué fija |
| --- | --- |
| V01 | Ocho configuraciones inválidas rechazadas; sin configurar no hay espera; presupuesto 33.333 ms. |
| V02 | Reparto exacto a 30 FPS, `BehindBudget` al agotar el presupuesto, rechazo de NaN/infinito. |
| V03 | Sobrepeso de 4 ms → corrección 2 ms (media exponencial); sobrepeso negativo no premia; informes inválidos rechazados. |
| V04 | La corrección satura en el máximo configurado y nunca supera el pendiente. |
| V05 | A 60 FPS el reparto también cuadra; dos pacers con la misma secuencia dan el mismo plan. |
| V06 | Las claves INI llegan al módulo; fuera de rango y duplicadas se rechazan. |

## 5. Límites explícitos

- **No mide ni duerme.** `reportSleep` recibe lo que el consumidor midió; sin consumidor nativo no hay corrección real.
- **El sobrepaso es específico de la plataforma.** El modelo no asume 14 ms ni ningún valor concreto: aprende lo que se le reporta, con tope configurable.
- **Sin GIRO real.** La fase de giro es un número; ejecutarla (y su coste de CPU) corresponde al adaptador.
- **Sin verificación en juego ni en Windows x86.**
- **No sustituye a Framerate Vigilante**: este módulo solo cubre el limitador, no las decenas de constantes por frame del mod.

## 6. Siguiente paso

Conectar `plan()` al bucle real del juego tras la puerta de acreditación, medir la distribución de frametimes a 30 FPS con RX 550 y comparar el porcentaje de frames fuera de presupuesto antes y después.
