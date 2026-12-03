# COMPAT-005 · Contrato y adaptador pasivo de Traffic AI

## Checkpoint 0. Revisión y reserva

Base Core `b861ddf404294c85d351f1924813452fadfb9d33`, rama `codex/compat-005-passive-traffic`. Se leyeron el protocolo pre-GTA, las instrucciones y el flujo del Hub, el informe COMPAT-004 y la corrección COMPAT-005. COMPAT-004 informó 5/5 dirigidas en Win32 Release, evidencia de GitHub Copilot CLI. Este checkpoint no incluye ejecuciones propias. El catálogo vigente de PROJECTS tiene seis entradas principales y menciona Car Owner aparte. El catálogo de COMPAT-004 omite Police AI. Se verificarán los nueve repositorios y sus identificadores antes de fijarlos. Se preservará el prefijo ABI 1.0 y se resolverán identidad, callbacks y agotamiento de contadores en una revisión menor. Traffic AI tiene ramas concurrentes para lectores offline y validación diagnóstica. El adaptador se desarrollará en el host experimental de Core y quedará fuera de los targets productivos. Sin D4, hooks, ASI de producción, GTA ni merge.

## Checkpoint 1. Catálogo y revisión de Traffic AI

El [catálogo del Hub](https://github.com/castrorios98/vanilla-plus-hub/blob/d2c529789f2b9f01ec9a437ab7d9e617adee4d7a/PROJECTS.md) fija nueve IDs únicos del 1 al 9. GitHub confirmó nueve repositorios distintos. Police AI vuelve al catálogo y Car Owner conserva su alcance de interoperabilidad. Los IDs locales de los fixtures anteriores permanecen bajo ABI 1.0. No equivalen a los IDs ABI 1.1 ni definen prioridad de dibujo nativo.

Rama de código Traffic `revision/nucleo-numerico` en `a97160a6a73595e4d0c4ab8f8ffdea25aaf2cc8b`. Se leyó `src/diagnostic/passive.cpp` (blob `311de77da36be72d8158744fa4a47e026fdbf33c`). El diagnóstico ya conecta `sample` a `gameProcessEvent` mediante Plugin-SDK y su salida D3 usa formato 2 por ventanas. Las ramas `chatgpt/traffic-019-log-reader` (`05735b18`) y `chatgpt/traffic-020-semantic-reader` (`f16edb8a`) sólo cambian lector offline, pruebas y documentación con respecto al baseline. `copilot/traffic-018-win32-validation` (`61ffbcbc`) sólo agrega documentación. El adaptador aislado no llamará al sampler ni al escritor. OWNER-TRAFFIC-018, D1/D2/D3 y sus ramas siguen independientes. D4 queda fuera de alcance.

Inspección estática. Git sin credenciales directas no abrió Traffic o Hub, pero el conector verificó sus contenidos y referencias. No se encontró compilador Win32 alternativo en PATH, ubicaciones LLVM habituales ni MinGW32 estándar.
