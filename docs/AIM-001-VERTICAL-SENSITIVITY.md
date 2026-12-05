# AIM-001 — sensibilidad vertical del ratón por relación de aspecto

**Estado:** ejecutado e integrado en `vcp_core`. Función pura; no lee entrada, no engancha nada.

## 1. Origen

SilentPatch lista una corrección de sensibilidad vertical del ratón y el encargo la nombra como segunda candidata. **No se ha verificado en esta sesión la constante ni la fórmula upstream**, por lo que el módulo implementa el mecanismo de forma independiente y no afirma paridad.

## 2. Modelo

```text
dy' = dy                         si la compensación está desactivada (comportamiento original)
dy' = dy * (4/3) / aspecto       si está activada
dx' = dx                         siempre
```

A 4:3 el factor es 1.0 (caso neutro). A 16:9 el movimiento vertical se reduce a 0.75, de modo que un desplazamiento vertical recorre la misma fracción de giro que a 4:3. El movimiento horizontal nunca se toca.

## 3. Rechazos

| Entrada | Resultado |
| --- | --- |
| `dx` o `dy` no finitos | `InvalidInput`, delta cero |
| `aspecto` fuera de 1.0–3.0 o no finito | `InvalidConfig`, delta cero |
| `reference_aspect` ≤ 0 o no finito | `InvalidConfig`, delta cero |

No se recorta silenciosamente: una relación de aspecto imposible indica un error del consumidor y debe verse.

## 4. Pruebas reales (Release)

```text
AIM-001: ok - 55 checks, 0 failed
```

| Suite | Qué fija |
| --- | --- |
| A01 | Desactivado por defecto: `dx` y `dy` intactos. |
| A02 | 16:9 → 0.75, 4:3 → 1.0, 5:3 → 0.8; `dx` intacto; signos negativos conservados. |
| A03 | Entradas no finitas, aspectos fuera de rango y configuración inválida rechazados sin movimiento. |
| A04 | Determinismo y cotas del factor en todo el rango soportado. |

## 5. Límites explícitos

- **No hay lectura de ratón ni de opciones del juego.** El consumidor debe pasar el aspecto real del viewport.
- **No cubre la inversión ni la aceleración** del ratón, solo la escala vertical por aspecto.
- **Sin verificación en juego ni en Windows x86.**
- **No sustituye a SilentPatch**: es una corrección aislada de su lista.

## 6. Siguiente paso

Aplicar el factor en el punto de consumo de entrada tras la puerta de acreditación y comparar en 4:3, 16:9 y 21:9 que un giro de 360° horizontal y vertical requiere el mismo desplazamiento físico.
