# CORE-STREAM-002 — Capturador externo PowerShell

Base exacta: `b8b9c110f84e203acd8cddc25a6dd48999f7f316`. Rama: `codex/core-stream-002`. Responsable: Codex Desktop. Alcance exclusivo de herramienta, prueba externa y documentación. Sin turno de compilación.

Revisados CORE-STREAM-001, AGENTS, WORKFLOW, TASKS, PROJECTS, el protocolo pre-GTA y [ECOSYSTEM-001](https://github.com/castrorios98/vanilla-plus-hub/blob/b5c06ac7f02783166e76963c0ca6993afe790e4b/compatibility/INTEROPERABILITY.md). El motor conserva la propiedad del streaming. El capturador consume metadatos de proceso, volumen y contadores del sistema. Solo escribe evidencia en un directorio externo. Sin DLL, ABI, escritor de streaming, hooks, teclas globales, dependencias obligatorias ni cambios de comportamiento de los mods. La ausencia de datos degrada únicamente la métrica afectada. Una validación ajena al juego no autoriza una prueba de campo ni certifica coexistencia.

Plan: probar interfaces nativas de Windows, implementar captura con identidad por PID y hora de inicio, validar selección de dispositivo, nombres locales, muestras ausentes, episodios y cierre al perder el proceso.

## Comprobación de las interfaces

Windows PowerShell 5.1 devolvió una muestra PDH real de memoria (`Get-Counter`, estado 0). `HKEY_PERFORMANCE_DATA` devolvió tablas de nombres en inglés y español para los mismos índices. Las rutas de Perflib del registro ordinario no estaban disponibles y `Get-Partition` devolvió acceso denegado de CIM. La herramienta usará las tablas dinámicas y las instancias anunciadas por PDH. Se asociará la letra del volumen con una instancia física única y se dejará la métrica vacía si la asociación no es demostrable. Se limitará la captura a una consulta PDH, rutas concretas, muestras acotadas y una verificación de identidad por intervalo.
