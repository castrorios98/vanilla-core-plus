# Suite experimental de resistencia de Vanilla Core Plus

Base elegida: `94aa1a4e30c802d83ee11385ec95e118bafc274f` (COMPAT-012), verificada en GitHub y en checkout local limpio. Rama experimental `codex/core-resilience`. Esta base reúne el núcleo portable, el gateway de ABI experimental, los hosts de consumidores y el host ASI para ejecutable desconocido. No se trasladan hooks, módulos activos ni código de integración nativo.

Revisados AGENTS del proyecto y Hub, WORKFLOW, TASKS, PROJECTS, ECOSYSTEM-001 y el protocolo pre-GTA. La suite comprobará únicamente productores y consumidores de prueba, propiedad de recursos y bajas en host aislado. No cambia las dependencias ni el comportamiento de los mods. No autoriza instalar Core o probarlo en GTA.

Se encontró Visual Studio Build Tools con MSVC y los archivos de runtime ASan i386. Su funcionamiento todavía debe demostrarse. Plan: reutilizar fixtures existentes, registrar muestras tras calentamiento, usar un control de retención deliberada y someter los hosts a pruebas con límite de tiempo.
