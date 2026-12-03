# CORE-STREAM-002 — Capturador externo PowerShell

Base exacta: `b8b9c110f84e203acd8cddc25a6dd48999f7f316`. Rama: `codex/core-stream-002`. Responsable: Codex Desktop. Alcance exclusivo de herramienta, prueba externa y documentación. Sin turno de compilación.

Revisados CORE-STREAM-001, AGENTS, WORKFLOW, TASKS, PROJECTS, el protocolo pre-GTA y [ECOSYSTEM-001](https://github.com/castrorios98/vanilla-plus-hub/blob/b5c06ac7f02783166e76963c0ca6993afe790e4b/compatibility/INTEROPERABILITY.md). El motor conserva la propiedad del streaming. El capturador consume metadatos de proceso, volumen y contadores del sistema. Solo escribe evidencia en un directorio externo. Sin DLL, ABI, escritor de streaming, hooks, teclas globales, dependencias obligatorias ni cambios de comportamiento de los mods. La ausencia de datos degrada únicamente la métrica afectada. Una validación ajena al juego no autoriza una prueba de campo ni certifica coexistencia.

Plan: probar interfaces nativas de Windows, implementar captura con identidad por PID y hora de inicio, validar selección de dispositivo, nombres locales, muestras ausentes, episodios y cierre al perder el proceso.
