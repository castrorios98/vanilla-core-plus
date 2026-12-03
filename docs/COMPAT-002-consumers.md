# COMPAT-002 · Consumidores Vanilla Plus en un host aislado

## Checkpoint 0 · Alcance y reutilización

Base exacta `a80d2e7f618bffbaf944f36c5c3864fd0c077690`, rama `codex/compat-002-consumers`. Se revisaron POLICE-007, Hub #2, instrucciones/protocolo y los contratos de TickBroker y la ABI v3 de COMPAT-001. El HEAD de la rama anterior sólo añade documentación al commit probado. Se reutilizarán el coordinador, el catálogo de sitios, la reserva de propietario y los tokens; se ampliará la negociación de subconjuntos y se modelarán cinco consumidores de prueba sin portar código de juego. Conservar el comportamiento de los fixtures antiguos. No hay compilaciones ni pruebas nuevas en este checkpoint. Ningún ASI, hook ni acceso a GTA.
