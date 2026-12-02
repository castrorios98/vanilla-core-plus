# CORE-AUDIT-001 · Auditoría independiente del candidato

**Candidato:** `99bc376ec7ab151c21a8b80abed0af9a23f1a303`
**Rama de trabajo:** `copilot/core-003-independent-audit`
**Estado global:** **BLOQUEADA PARA PRE-GTA**

Esta auditoría es estática y limitada al SHA exacto. No realizó compilaciones nuevas, no accedió a GTA, no activó parches, no fusionó ramas y no modificó código funcional.

## Resumen ejecutivo

El candidato conserva una superficie pasiva: el ASI no lee ni escribe memoria de GTA, no instala hooks ni provee un parche activo. `InitializeASI` ocurre fuera de `DllMain` y el estado de arranque es terminal e inerte sin una huella aprobada. La integración del host sintetico y las pruebas portables son consistentes con el alcance declarado.

No hay aprobación pre-GTA. Quedan pendientes compatibilidad real con loaders/mods, descarga en caliente, prueba en GTA y auditoría de un módulo activo.

## Hallazgos por severidad

### Alta

1. **Puerta de integración aún no aprobada.** El candidato no contiene registros de builds aprobados ni conecta configuración/métricas a la ejecución del ASI; la inspección termina siempre en `UnrecognizedBuild` salvo fallo de E/S. Esto es seguro por fail-closed, pero bloquea cualquier transición a diagnóstico operativo o a parche activo.
2. **Compatibilidad real no demostrada.** CORE-CODEX-004 valida UAL 10.1.0 en un host sintético, no GTA ni otros proxies/mods reales. No hay prueba de descarga en caliente ni convivencia con SilentPatch, MixSets, OLA, Proper Streaming, Project2DFX o Framerate Vigilante.

### Media

3. **Trazabilidad del protocolo incompleta en el candidato.** `AGENTS.md` enlaza `docs/PROTOCOLO_VALIDACION_PRE_GTA.md`, pero ese archivo no existe en el árbol del candidato ni en `main`/`eec76a1846750cc43a229ce4bfeb6bb007316fd4`; existe recuperable en el SHA histórico `638483c6aaf0e87ab10db8c814951eea58353139`.
4. **Cobertura de CI no alcanza a la rama de auditoría.** `Actions 46982576365` verificó exactamente el SHA candidato en `codex/core-003-hardening`: éxito Release/Debug Win32, Linux Release y ASan/UBSan. La rama `copilot/core-003-independent-audit` no existía al corte y el workflow no la lista; el informe no modifica el código probado.
5. **El costo en recursos no está atribuido.** CORE-CODEX-003 observa handles/memoria del host sintético después de cargas/descargas, sin umbral global ni atribución por componente. CORE-CODEX-004 observa +32 KiB de memoria privada entre Sleep consecutivos en el proceso completo; no permite concluir ausencia de fugas ni atribuirlos a Core.

### Baja

6. **Autenticidad del loader no confía localmente.** El ZIP y la DLL UAL tienen hashes publicados, pero Windows informó cadena Authenticode no confiable. El identificador oficial fue confirmado, no se modificó la política y no se debe inferir confianza completa.
7. **Contrato interop continúa sintético.** `TickBroker` y el host DLL no forman exportaciones de producción ni una negociación real con otros mods. Las guardas son cooperativas y no protegen contra punteros inválidos, callbacks defectuosos o descarga asincrónica.

## Contraste con CORE-CODEX-003

Las afirmaciones de 003 son consistentes con el diff y CI:

- Linux Release explícito: 5/5.
- Linux ASan/UBSan: 5/5.
- Win32 Release: 8/8.
- Win32 Debug: 8/8.
- El run `46982576365` tiene el head SHA exacto `99bc376ec7ab151c21a8b80abed0af9a23f1a303`.
- No se encontraron cambios funcionales posteriores al SHA en los commits documentales siguientes.

Las pruebas locales reportadas no se reproducieron en esta auditoría; se aceptan como resultados reportados, no como validación independiente.

## Contraste con CORE-CODEX-004

El informe está respaldado por el commit `03114249b96e2f8aa46531ed8a94be658136e142` y describe el alcance correctamente como host sintético con UAL real:

- Controles negativos: 3/3.
- Controles positivos: 3/3.
- Todas las ejecuciones terminaron con salida 0.
- Se verificaron ZIP, DLL, ASI y host por SHA-256.
- UAL registró carga fuera de loader lock; el host no llamó `InitializeASI`.
- No se forzó descarga en caliente.
- No se probó GTA, carga real de otros mods ni ausencia general de fugas.

## Arquitectura y estabilidad

- Lectura de EXE: usa memoria propia y límites de 32 MiB, PE32 i386 y errores acotados.
- Inicialización: CAS a `InProgress`, estado terminal posterior y sin escrituras ni hooks.
- Concurrencia: las rutas cooperativas rechazan alta/baja/dispatch concurrentes o reentrada; la interfaz no ofrece una barrera de seguridad para clientes maliciosos.
- Configuración: parser transaccional y valores por defecto seguros; entradas inválidas no conservan módulos parcialmente activos.
- Recursos: buffers y registros tienen capacidades acotadas; el log se protege con mutex.
- Errores: tamaños, rutas, PE, E/S y asignaciones producen estados terminales o resultados explícitos.

Riesgo residual: el modelo sintético de parches no implementa memoria nativa, protección de páginas, ABA real, flush de caché ni reversión operativa. No debe convertirse directamente en un parche del juego.

## Compatibilidad prevista

No se encontró dependencia de API C++ compartida ni modificación de ABI existente en el ASI pasivo. Los únicos exports actuales son de diagnóstico. La compatibilidad con otros mods no se puede confirmar hasta ejecutar escenarios reales fuera de GTA con dos o más loaders/plugins y registrar licencias, rutas de carga y conflictos.

## Matriz pre-GTA

| Puerta | Estado | Evidencia |
|---|---|---|
| 1. Arquitectura e integración | PENDIENTE | Diff, bootstrap y interop revisados; integración GTA y compatibilidad real pendientes |
| 2. Pruebas portables | APROBADA EN SU ALCANCE | CI Release/Sanitizers/Win32 exacto; faltan fuzzing PE/SHA y pruebas reales de retención |
| 3. Host/loader Windows | APROBADA EN SU ALCANCE | UAL 10.1.0 sintético positivo/negativo; falta GTA y hot unload |
| 4. Seguridad de parches activos | PENDIENTE | Modelo sintético completo; no módulo ni parche nativo aprobado |
| 5. Auditoría independiente | EN CURSO, NO APROBADA | Este informe y ausencia de acceso GTA |
| 6. Autorización propietario | BLOQUEADA | No existe autorización y siguen existiendo puertas pendientes |

## Pruebas faltantes

1. SHA de Release/Debug exactos, PE32/i386, dependencias y exports, si el artefacto autorizado está disponible.
2. Carga/descarga caliente real con UAL y proxies compatibles, con procesos frescos y repetición.
3. Convivencia con cada mod crítico del protocolo, carga duplicada y conflictos de hooks/exportaciones.
4. Fuzzing acotado reproducible de PE, SHA, configuración y rutas Win32 con semillas registradas.
5. Stress prolongado de concurrencia de inicialización, tick e unload; ASan/UBSan no sustituyen validación Win32 real.
6. Prueba de hot reload y unload UAL, interop de dos DLL reales y caso de puntero/callback inválido.
7. Prueba aislada de patching sintético con modificación externa y compensación parcial fallida, antes de implementar memoria nativa.
8. Primera prueba GTA exclusivamente pasiva, en copia respaldada, tras autorización explícita.
9. Baseline A/B post-GTA de arranque/cierre, carga de partidas, RAM/VRAM, I/O y frametime mediano/p95/p99.

## Riesgos pendientes y correcciones propuestas

- Restaurar el protocolo como archivo versionado en `main` y el candidato, o anclar explícitamente el SHA histórico y verificarlo en CI.
- Publicar un candidato nominativo/branch SHA y añadir la rama independiente al workflow o usar PR/check.
- Agregar un registro de builds aprobados únicamente después de autorización y evidencia exacta.
- Mantener el ASI diagnóstico hasta cerrar compatibilidad real; no habilitar hooks ni escrituras.
- Añadir perfiles aislados de recursos por componente si se demuestra que el incremento puede atribuirse.
- Definir una matriz real de compatibilidad y fallback antes de integrar con otros mods.
