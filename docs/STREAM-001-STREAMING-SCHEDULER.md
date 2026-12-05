# STREAM-001 — planificador de streaming acotado (Proper Streaming)

**Estado:** CANDIDATO PORTABLE EJECUTADO E INTEGRADO EN `vcp_core`. No lee el disco, no conoce recursos reales, no modifica memoria del juego y no está llamado desde el ASI.

## 1. Fuente verificada y licencia

| Dato | Valor |
| --- | --- |
| Producto | Proper Streaming v1.1, Junior_Djjr / MixMods, publicado el 2026-10-16, actualizado el 2026-11-17 |
| Distribución | ASI + INI, **sin repositorio de código ni licencia publicados** |
| Comportamiento público confirmado | preload de LODs para evitar “agujeros azules”; menos lecturas de disco y stutters; descarga automática de assets no necesarios al acercarse al límite de streaming/RAM |
| No implementado aquí | Texture Bridge (proceso externo de 64 bits), Mipmap Streaming, recarga en caliente |

**Reutilización:** ninguna. Al no existir código ni licencia, solo se usó la descripción pública; el módulo no afirma paridad con el mod y no reproduce su arquitectura.

## 2. Mecanismos implementados

| Mecanismo | Por qué ayuda en HDD |
| --- | --- |
| Cola de precarga con prioridad por distancia | Atiende primero lo que el jugador va a ver, no el orden de llegada. |
| Tope de peticiones por frame (`RequestsPerFrame`) | Evita ráfagas que bloquean el hilo principal; mantiene el frametime. |
| Presupuesto de tiempo por frame (`FrameBudgetMicros`) | Acota el coste aunque el disco sea lento o el modelo de coste cambie. |
| Deduplicación y cancelación | Un recurso ya residente no se vuelve a pedir; una petición obsoleta no gasta E/S. |
| Descarga por presión de memoria (`EvictBelowPercent`) | Libera primero lo más lejano y nunca lo fijado (`pinned`), acercando el working set al presupuesto de MEM-001. |
| Estado fijo, sin asignación | Coste predecible y sin fragmentación en un proceso de 32 bits. |

El presupuesto de MEM-001 se usa como entrada de `evictToBudget`: el objetivo es `presupuesto × EvictBelowPercent / 100`. No se duplica el cálculo de memoria.

## 3. Configuración INI

| Clave | Predeterminado | Rango |
| --- | --- | --- |
| `RequestsPerFrame` | 4 | 1–32 |
| `FrameBudgetMicros` | 2000 | 100–20000 |
| `EvictBelowPercent` | 75 | 50–95 |

Se validan en el parser común; un valor fuera de rango rechaza el INI entero con su línea.

## 4. Pruebas reales (Release, comprobaciones activas)

```text
CONFIGURE_EXIT=0  BUILD_EXIT=0
STREAM-001: ok - 926 checks, 0 failed
```

| Suite | Qué fija |
| --- | --- |
| E01 | Rechazo de topes 0/33, presupuestos 99/20001 y porcentajes 49/96; un scheduler sin configurar no hace nada. |
| E02 | 256 peticiones aceptadas, la 257 cae por cola llena; duplicados (en cola o residentes) rechazados y contados. |
| E03 | Tope de 4 por frame con 10 pendientes; el frame siguiente reanuda. |
| E04 | Presupuesto de 2000 µs: cuatro peticiones de 600 µs; timestamp no monótono rechazado. |
| E05 | Prioridad por distancia y desempate por id, determinista. |
| E06 | Cancelación de una petición pendiente y rechazo de cancelar lo ya cancelado. |
| E07 | Presión de memoria: se descarga primero lo más lejano, nunca lo fijado; si todo está fijado no se fuerza nada. |
| E08 | Contabilidad de residentes: actualización de tamaño por delta, descarga, capacidad máxima. |
| E09 | 100 peticiones a 4 por frame terminan exactamente en 25 frames, sin inanición. |
| E10 | Dos schedulers con la misma secuencia producen las mismas salidas. |

## 5. Límites explícitos

- **No hay E/S ni recursos reales.** El módulo no abre IMG, no conoce `.dff`/`.txd` y no decide qué precargar: recibe ids ya resueltos.
- **No hay medida de HDD.** La reducción de stutter es de diseño (ráfagas acotadas), no medida en un disco real.
- **No reproduce Texture Bridge ni Mipmap Streaming.** Son partes centrales del mod actual y quedan fuera por requerir un proceso auxiliar y gestión de VRAM.
- **Sin hilo propio ni bloqueo del juego.** Todo se ejecuta en el hilo del llamador.
- **Sin GTA ni Win32 x86.**

## 6. Siguiente paso

Conectar la cola a un consumidor real de `CStreaming` acreditado (ids, tamaños y distancias verificados), medir el frametime con HDD y comparar la tasa de “agujeros azules” antes/después.
