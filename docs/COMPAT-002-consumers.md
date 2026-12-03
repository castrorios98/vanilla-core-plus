# COMPAT-002 · Consumidores Vanilla Plus en un host aislado

## Checkpoint 0 · Alcance y reutilización

Base exacta `a80d2e7f618bffbaf944f36c5c3864fd0c077690`, rama `codex/compat-002-consumers`. Se revisaron POLICE-007, Hub #2, instrucciones/protocolo y los contratos de TickBroker y la ABI v3 de COMPAT-001. El HEAD de la rama anterior sólo añade documentación al commit probado. Se reutilizarán el coordinador, el catálogo de sitios, la reserva de propietario y los tokens; se ampliará la negociación de subconjuntos y se modelarán cinco consumidores de prueba sin portar código de juego. Conservar el comportamiento de los fixtures antiguos. No hay compilaciones ni pruebas nuevas en este checkpoint. Ningún ASI, hook ni acceso a GTA.

## Checkpoint 1 · Capacidades y adaptadores

El coordinador conserva el comportamiento predeterminado de COMPAT-001 y permite anunciar un subconjunto que valida también al suscribir/publicar. Se reutiliza la ABI v3 y la reserva sintética única de sitios. Los cinco perfiles compilan el mismo adaptador en DLL independientes. Traffic, Police y Car Owner requieren procesamiento y reinicio. Gas requiere esos dos sitios y puede añadir ambos dibujos. GPS requiere además minimapa, con mapa opcional. La política de mínimos es una decisión del fixture, no un requisito validado de los mods existentes.

El adaptador exige generación actual y capacidades mínimas, registra por perfil y conserva tokens de limpieza ante un fallo de baja. Tick produce sólo un estado temporal de prueba; restart lo limpia; el dibujo lo consume sin actualizar procesamiento. Win32 Release con ASI desactivado: compilación de las cinco DLL y CTest dirigido COMPAT-001/coordinador 2/2. Las cinco DLL todavía no se ejecutaron. Siguiente: host de integración y pruebas de reversión, capacidades y recursos.
