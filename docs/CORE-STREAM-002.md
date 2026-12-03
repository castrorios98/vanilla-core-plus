# CORE-STREAM-002 — Capturador externo PowerShell

Base exacta: `b8b9c110f84e203acd8cddc25a6dd48999f7f316`. Rama: `codex/core-stream-002`. Responsable: Codex Desktop. Alcance exclusivo de herramienta, prueba externa y documentación. Sin turno de compilación.

Revisados CORE-STREAM-001, AGENTS, WORKFLOW, TASKS, PROJECTS, el protocolo pre-GTA y [ECOSYSTEM-001](https://github.com/castrorios98/vanilla-plus-hub/blob/b5c06ac7f02783166e76963c0ca6993afe790e4b/compatibility/INTEROPERABILITY.md). El motor conserva la propiedad del streaming. El capturador consume metadatos de proceso, volumen y contadores del sistema. Solo escribe evidencia en un directorio externo. Sin DLL, ABI, escritor de streaming, hooks, teclas globales, dependencias obligatorias ni cambios de comportamiento de los mods. La ausencia de datos degrada únicamente la métrica afectada. Una validación ajena al juego no autoriza una prueba de campo ni certifica coexistencia.

Plan: probar interfaces nativas de Windows, implementar captura con identidad por PID y hora de inicio, validar selección de dispositivo, nombres locales, muestras ausentes, episodios y cierre al perder el proceso.

## Comprobación de las interfaces

Windows PowerShell 5.1 devolvió una muestra PDH real de memoria (`Get-Counter`, estado 0). `HKEY_PERFORMANCE_DATA` devolvió tablas de nombres en inglés y español para los mismos índices. Las rutas de Perflib del registro ordinario no estaban disponibles y `Get-Partition` devolvió acceso denegado de CIM. La herramienta usará las tablas dinámicas y las instancias anunciadas por PDH. Se asociará la letra del volumen con una instancia física única y se dejará la métrica vacía si la asociación no es demostrable. Se limitará la captura a una consulta PDH, rutas concretas, muestras acotadas y una verificación de identidad por intervalo.

## Primera implementación y bloqueo de ejecución directa

El [capturador](https://github.com/castrorios98/vanilla-core-plus/blob/36cd91feba46965cf05f62957d9242a7b03dae5a/tools/Collect-Streaming.ps1) implementa captura PDH local, identidad de proceso, volumen e instancia, marcas UTC, CSV y resumen. El parser de Windows PowerShell 5.1 no informó errores. La invocación del archivo .ps1 devolvió `PSSecurityException / UnauthorizedAccess` porque la sesión tiene deshabilitada la ejecución de scripts. No se cambió la política. Pendiente comprobar si hay un host PowerShell ya autorizado para ejecutarlo y, en su defecto, acotar la evidencia a las interfaces y a pruebas estáticas.

## Ruta de validación

La política efectiva local es `Restricted`; no se encontró otra instalación de PowerShell utilizable. Se prepara una prueba específica Windows en GitHub Actions desde la rama experimental, con un proceso PowerShell que espera y un reemplazo controlado. Se comprobarán CSV, localización, PID, disco, marcas, rechazo, salida anticipada y conservación de muestras. El runner no modifica la política del equipo del propietario.

## Primer resultado de GitHub Actions

[Windows smoke 47040954464](https://github.com/castrorios98/vanilla-core-plus/actions/runs/47040954464) falló. El capturador reportó disco físico `0 C:`

## Corrección del descubrimiento y repetición

Los conjuntos de instancia única como RAM exponen sus rutas en `Paths`, no en `PathsWithInstances`. En la consulta local en español, el conjunto clásico de proceso devolvió nombres repetidos al enumerar instancias. La consulta PDH con prefijo y el contador ID sí distinguió `powershell` de `powershell#1`, y el conjunto V2 también confirmó el PID. El capturador usa el prefijo concreto devuelto por PDH y vuelve a comprobar el ID en cada muestra. La prueba conserva un handle del capturador para leer su código de salida tras la espera. Ambos scripts pasaron el parser. La ejecución de repetición se disparó desde `2c313e58a98334eb7fc302d1a725e3347d39d2a5`.

## Validación final

[GitHub Actions 47041274413](https://github.com/castrorios98/vanilla-core-plus/actions/runs/47041274413) completó con éxito el smoke de Windows PowerShell 5.1 en `2c313e58a98334eb7fc302d1a725e3347d39d2a5`. La prueba ejecutó procesos PowerShell ajenos a GTA, con dos procesos del mismo nombre. Confirmó:

- 8/8 muestras de la toma nominal, volumen `C:\`, instancia de disco `0 C:\` y PID correcto en las ocho muestras. La detección del proceso utilizó el conjunto clásico `Process` y la instancia `powershell#1`.
- Ocho valores de actividad de disco, CPU, RAM y memoria gráfica de adaptador; cuatro valores de latencia media de lectura en intervalos con lecturas. Las celdas de latencia sin lecturas quedaron vacías. En la primera ejecución fallida, las métricas de RAM y proceso no descubiertas quedaron vacías mientras disco, CPU, GPU y las marcas sí se conservaron.
- Dos marcas UTC en el orden esperado, rechazo de nombre incompatible con el PID y rechazo de una marca enviada con la captura cerrada. La salida del proceso original conservó las muestras parciales y reportó pérdida de identidad; el proceso de reemplazo no entró en el CSV.
- 156 ms de CPU del observador durante unos 8,10 s de captura en ese runner, sin contar descubrimiento ni exportación. Es una medida de una toma sintética, sin extrapolación al equipo o al juego.
- En el equipo local, dos muestras PDH directas con nombres en español devolvieron RAM, lecturas de la instancia `1 C:` y el PID de la sesión. También se verificaron las rutas clásicas con sufijo `#1`. La invocación completa del archivo local sigue bloqueada por `Restricted`. El runner acredita la ejecución completa con sus contadores; no se cambió política ni se ejecutó GTA.

## Uso en un host autorizado

Herramienta `tools/Collect-Streaming.ps1`, sólo Windows PowerShell 5.1, PDH y APIs incluidas en Windows. Funciona con un proceso ya existente y accesible con la cuenta actual. El valor predeterminado es `gta_sa` por nombre; si aparecen varios, use el PID observado. Para una prueba aislada en una máquina donde la política permite el script, use como objetivo la sesión PowerShell actual:

```powershell
.\tools\Collect-Streaming.ps1 -TargetPid $PID -OutputRoot "$env:TEMP" -Samples 15
```

Para una toma de campo autorizada y en copia respaldada, use `-ProcessName gta_sa` o `-TargetPid <PID>`. Cree primero la carpeta externa de salida. Si es posible, use un disco físico distinto al del ejecutable para minimizar interferencias. El capturador imprime la ruta de sesión. Desde otra consola, registre los episodios durante la toma y antes de que se cierre la sesión:

```powershell
.\tools\Collect-Streaming.ps1 -Session 'RUTA-DE-SESION' -Mark Start -Label 'Edificio plaza'
.\tools\Collect-Streaming.ps1 -Session 'RUTA-DE-SESION' -Mark End -Label 'Edificio plaza'
```

`Note` admite observaciones puntuales. Las marcas representan el reloj UTC del operador, con su incertidumbre humana. Si cambiar de ventana puede afectar el episodio, conviene usar un observador. Se generan `samples.csv`, `episodes.csv` y `summary.txt`; la subcarpeta `markers` conserva el registro original de marcas. El resumen indica instancias utilizadas, cobertura, promedios, máximos y estado. Un cambio de PID o de época de proceso cierra la captura; use una nueva sesión para el reemplazo.

La herramienta limita el sondeo a una consulta periódica de rutas concretas, con un intervalo de 1 a 10 segundos y 2 a 900 muestras. La identificación de disco exige una ruta local sin puntos de reanálisis y una asociación única de letra a instancia física PDH; si el sistema no ofrece esa relación, el disco queda sin atribuir. La GPU se reporta por uso de memoria agregado de hasta ocho instancias de adaptador, sin atribuirlo al PID ni equipararlo con un presupuesto de residencia. La CPU de proceso es el contador de Windows y puede sumar varios núcleos. Las celdas vacías representan falta de una muestra válida. La exportación tras la toma evita escribir una fila por intervalo; un cierre forzoso del propio capturador puede perder la captura en memoria.

Se mantienen los límites de CORE-STREAM-001: PDH no recoge tiempos de fotograma, archivos por operación ni el estado de las colas internas. No hay diagnóstico causal, prueba de campo ni certificación de coexistencia. No se abrió GTA, no se instaló ningún componente y no se introdujo código de producción ni cambios de memoria. No hubo merge. Fuentes primarias: [Get-Counter](https://learn.microsoft.com/en-us/powershell/module/microsoft.powershell.diagnostics/get-counter/) y [tablas de nombres de rendimiento](https://learn.microsoft.com/en-us/windows/win32/perfctrs/using-the-registry-functions-to-consume-counter-data).
