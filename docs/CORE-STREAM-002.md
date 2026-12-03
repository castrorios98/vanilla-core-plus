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
