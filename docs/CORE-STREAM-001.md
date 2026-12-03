# CORE-STREAM-001 — Diagnóstico externo de streaming

## Alcance y referencias

Informe de Codex Desktop en `codex/core-stream-001`, base `eec76a1846750cc43a229ce4bfeb6bb007316fd4`. Entregable documental con comprobación de herramientas en un proceso ajeno a GTA. Sin turno de compilación, ejecución del juego, instalación, hooks, inyección, escrituras en memoria ni cambios en mods.

- [PERF-001](https://github.com/castrorios98/vanilla-core-plus/issues/4) fija GTA SA 1.0 US x86, 1080p, 30 FPS, Ryzen 5 5600, RX 550 4 GB, 16 GB y HDD como referencia. Requiere rutas repetibles, condiciones de caché documentadas, inventario, percentiles, bloqueos, presión de recursos y coste del observador. El issue sigue abierto.
- [VIS-002](https://github.com/castrorios98/vanilla-core-plus/issues/7) y su [auditoría de Project2DFX](https://github.com/castrorios98/vanilla-core-plus/blob/341d6ebaff0ba24d460f296728145bd2c8870acd/docs/vis-002-project2dfx.md) separan impostores de tráfico, LOD/fade, niebla y recursos. Su A/B de vehículos distantes no resuelve por sí solo la carga tardía de edificios, calles y texturas. Se reutilizan el control de cámara, hora, clima, partida y repeticiones.
- El Hub recoge un síntoma reportado, no una atribución. El registro GPS `missing=0 requested=0` describe su propio diagnóstico de radar y no permite estimar las colas de modelos/TXD ni la presión del sistema.
- El [protocolo pre-GTA](https://github.com/castrorios98/vanilla-core-plus/blob/eec76a1846750cc43a229ce4bfeb6bb007316fd4/docs/PROTOCOLO_VALIDACION_PRE_GTA.md) se leyó en la base vigente. Las puertas de candidatos Core siguen vigentes. Se diseña una observación externa para una futura sesión autorizada, en copia respaldada. La presente tarea termina sin abrir GTA.

## Herramientas comprobadas en Windows, sin GTA

- `typeperf.exe` 10.0.26100.9711 enumeró contadores localizados en español, incluidas las categorías de disco físico, Memoria, V2 del proceso, GPU Process Memory y GPU Adapter Memory. Una captura `typeperf "\Memoria\MBytes disponibles" -si 1 -sc 4 -f CSV -o <archivo>` terminó con código 0 y produjo cuatro filas fechadas más la cabecera PDH. La enumeración sola no confirma muestras válidas de todas las categorías.
- `wpr.exe` 10.0.26100.9818 anunció perfiles `DiskIO`, `FileIO`, `CPU`, `GPU` y `GeneralProfile`. Con WPR inicialmente inactivo, el intento `wpr -start DiskIO.light -start FileIO.light` devolvió acceso denegado (`0x80070005`). La comprobación posterior confirmó que WPR seguía inactivo. No hubo ETL ni se elevaron privilegios. El bloqueo se refiere a esta sesión.
- `Get-CimInstance` y `Get-CimClass` devolvieron `0x80041003`. Se observaron los ejecutables `perfmon`, `resmon`, `logman` y `tracerpt`; su presencia no equivale a una captura validada. WPA y PresentMon no se localizaron en PATH, y WPA tampoco en la ubicación estándar de Windows Performance Toolkit que se consultó.
- El diseño usará PDH vía `typeperf` como nivel mínimo y dejará ETW para una sesión futura con permisos y analizador ya disponibles. Se contrastaron las opciones de inicio, perfiles y parada con la [documentación oficial de WPR](https://learn.microsoft.com/en-us/windows-hardware/test/wpt/wpr-command-line-options).
