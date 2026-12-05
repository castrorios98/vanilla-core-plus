# MEM-001 — presupuesto configurable de memoria y streaming

**Estado:** CANDIDATO PORTABLE EJECUTADO E INTEGRADO EN `vcp_core`. Calcula un presupuesto; no asigna memoria, no escribe el INI del juego, no lee memoria de GTA, no se probó en GTA y no está llamado desde el ASI.

## 1. Contraste con la funcionalidad sustituida

No se usó código upstream. MixSets es un ASI cerrado; Proper Streaming e Improved Streaming distribuyen binarios y documentación. Se contrastó únicamente el **comportamiento público documentado**:

- MixSets expone `StreamMemory` en **MB** (no bytes), con rango público hasta **2048 MB**, recomienda **128 o 256 MB** para la mayoría de casos, **512 MB** con modelos y texturas HD y **evitar más de 1024 MB sin LargeAddress** (comentarios del `MixSets.ini` 4.x distribuido públicamente, p. ej. [copia del INI](https://github.com/TeamVanillaRND/GTA-San-Andreas-v1.3.0/blob/master/modloader/Plugins/GameEngine/MixSets/MixSets.ini)).
- Improved Streaming documenta el mismo objetivo (evitar huecos en el mapa y precargar) y depende de Open Limit Adjuster y LargeAddress ([guía pública](https://gist.github.com/AlexRed29/137538777e48ed3ac472273917f90bda)).

Esas guías fijan las unidades (MB), el techo sin LAA (1024) y el techo absoluto (2048). **No** se afirma equivalencia con MixSets ni se copian sus constantes internas: la fórmula y la validación son de este proyecto.

## 2. Modelo

```text
physical  = min(RAM_instalada_MiB, espacio_de_direcciones_MiB)
usable    = physical − reserva_MiB
streaming = floor(usable × share_% / 100)
resident  = usable − streaming
bytes     = streaming × 1 048 576        (multiplicación comprobada)
```

| Regla | Motivo |
| --- | --- |
| `streaming ≤ RAM − reserva` | El presupuesto no describe un working set que dependa del archivo de paginación; en un equipo modesto con HDD eso evita thrashing. |
| `streaming ≤ 1024` sin LargeAddress | Límite documentado por MixSets para espacio de direcciones de 2 GB. |
| `streaming ≤ 2048` siempre | Techo documentado de `StreamMemory`. |
| Reserva mínima 128 MiB | Sistema operativo, drivers y datos no streaming. |
| Rechazo total ante configuración inválida | Un error de unidades (bytes en vez de MB) no debe producir un presupuesto creíble pero absurdo. |

## 3. Presupuestos calculados

| Escenario | RAM / reserva / VA / share | usable | streaming | resident | bytes |
| --- | --- | ---: | ---: | ---: | ---: |
| Equipo modesto, HDD | 1024 / 512 / 2048 / 50 % | 512 | **256** | 256 | 268 435 456 |
| Predeterminado | 2048 / 768 / 2048 / 60 % | 1280 | **768** | 512 | 805 306 368 |
| LargeAddress | 4096 / 768 / 3072 / 60 % | 2304 | **1382** | 922 | 1 449 132 032 |
| Máximo LAA | 4096 / 512 / 3072 / 80 % | 2560 | **2048** | 512 | 2 147 483 648 |

## 4. Pruebas reales

Entorno: `g++ 13.3.0` (WSL Ubuntu 24.04), `-O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror`, CMake 3.28.3.

```text
CONFIGURE_EXIT=0  BUILD_EXIT=0
MEM-001: ok - 595 checks, 0 failed
RUN_EXIT=0
```

| Suite | Qué fija |
| --- | --- |
| M01 | Presupuesto predeterminado y bytes exactos. |
| M02 | Equipo modesto de 1 GiB: 256 MB de streaming, suma usable correcta, sin overcommit. |
| M03 | LargeAddress: 1382 MB (suelo entero de 2304 × 60 %). |
| M04 | Bordes de share 10 % (128 MB) y 80 % (1024 MB exactos); 0/9/81/100 rechazados. |
| M05 | RAM 0, 511, 16385 y `UINT64_MAX` → `InvalidTotal`, salida toda a cero. |
| M06 | Reserva 0, 127, igual a RAM y mayor → `InvalidReserve`. |
| M07 | Espacio de direcciones 0, 1023, 3073, `UINT64_MAX` → `InvalidAddressSpace`. |
| M08 | Mínimo 0, 63, 1025 → `InvalidMinimum`. |
| M09 | Usable 62 MB y streaming 74 MB bajo el mínimo de 96 → `InsufficientUsable`. |
| M10 | 1228 MB sin LAA → `StreamingTooLarge`; el mismo valor con LAA es válido; 2048 exactos aceptados. |
| M11 | 1 MiB = 1 048 576 bytes; desbordamiento de `mibToBytes` rechazado sin tocar la salida; `bytesToMib` trunca hacia abajo. |
| M12 | Rejilla de configuraciones: `streaming + resident == usable`, bytes coherentes, techos respetados, resultado determinista. |
| M13 | Todos los estados tienen mensaje no vacío. |

## 5. Límites explícitos

- **Sin medición real.** No se midió RAM, VRAM, tiempos de carga ni stalls de HDD; la afirmación de que el presupuesto evita thrashing es de diseño, no medida.
- **Sin perfil acreditado.** No hay todavía sección `[Streaming]` en el INI ni lectura de la RAM real del sistema; el módulo recibe la configuración ya validada.
- **Sin hook ni asignación.** No cambia el juego, no reserva memoria y no sustituye a MixSets ni a Proper Streaming.
- **Sin VRAM.** El modelo no incluye texturas en GPU, stack, heap del ejecutable ni fragmentación del espacio de direcciones.

## 6. Siguiente paso

Elegir el consumidor real (por ejemplo el presupuesto de streaming de `CStreaming`), verificarlo en el ejecutable 1.0 US autorizado y añadir una sección `[Streaming]` versionada al INI con pruebas de parseo antes de cualquier asignación real.
