# COMPAT-004 - Revisión independiente de ABI

## Checkpoint 0 - Inicio y alcance

- Issue: https://github.com/castrorios98/vanilla-plus-hub/issues/4
- Rama: `copilot/compat-004-audit`
- Base exacta: `52ec14bb2c7b5f2492c4fce0fcf95bbc18ec6dbe`
- Informe previo contrastado: `docs/COMPAT-003-abi.md`
- Alcance: layout ABI v1.0, lifetime del gateway, stale handles, descubrimiento,
  negociación, callbacks, generaciones, concurrencia, retirada, rendimiento y
  diseño de adopción pasiva de Vanilla Traffic AI.
- Restricciones: no GTA, ASI de producción, hooks, instalaciones nuevas ni merge.
- Estado: revisión iniciada. Sin hallazgos publicados aún.
- Próximo paso: inspeccionar implementación, pruebas y flujos de carga/retirada.
