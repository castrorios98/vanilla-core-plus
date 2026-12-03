# COMPAT-002 · Consumidores Vanilla Plus en un host aislado

## Checkpoint 0 · Alcance y reutilización

Base exacta `a80d2e7f618bffbaf944f36c5c3864fd0c077690`, rama `codex/compat-002-consumers`. Se revisaron POLICE-007, Hub #2, instrucciones/protocolo y los contratos de TickBroker y la ABI v3 de COMPAT-001. El HEAD de la rama anterior sólo añade documentación al commit probado. Se reutilizarán el coordinador, el catálogo de sitios, la reserva de propietario y los tokens; se ampliará la negociación de subconjuntos y se modelarán cinco consumidores de prueba sin portar código de juego. Conservar el comportamiento de los fixtures antiguos. No hay compilaciones ni pruebas nuevas en este checkpoint. Ningún ASI, hook ni acceso a GTA.

## Checkpoint 1 · Capacidades y adaptadores

El coordinador conserva el comportamiento predeterminado de COMPAT-001 y permite anunciar un subconjunto que valida también al suscribir/publicar. Se reutiliza la ABI v3 y la reserva sintética única de sitios. Los cinco perfiles compilan el mismo adaptador en DLL independientes. Traffic, Police y Car Owner requieren procesamiento y reinicio. Gas requiere esos dos sitios y puede añadir ambos dibujos. GPS requiere además minimapa, con mapa opcional. La política de mínimos es una decisión del fixture, no un requisito validado de los mods existentes.

El adaptador exige generación actual y capacidades mínimas, registra por perfil y conserva tokens de limpieza ante un fallo de baja. Tick produce sólo un estado temporal de prueba; restart lo limpia; el dibujo lo consume sin actualizar procesamiento. Win32 Release con ASI desactivado: compilación de las cinco DLL y CTest dirigido COMPAT-001/coordinador 2/2. Las cinco DLL todavía no se ejecutaron. Siguiente: host de integración y pruebas de reversión, capacidades y recursos.

## Checkpoint 2 · Host de integración Win32

El host carga cinco DLL distintas, en orden directo e inverso. Valida orden estable por dueño y cero duplicados en las trazas. Se probaron tres proveedores: todos los sitios, procesamiento/reinicio/minimapa y sólo procesamiento/reinicio. Gas degrada el dibujo opcional; GPS rechaza el último proveedor por falta de minimapa sin dejar suscripciones. Se rechazaron tabla nula, versión/tamaño incompatibles y una tabla válida de generación anterior tras sustituir el proveedor.

El fixture distingue callbacks de tick, mapa/minimapa y restart. Tras restart limpia el dato temporal, rechaza tick de época anterior y no dibuja el dato previo antes de recibir otro procesamiento. Se forzó un alta parcial por dueño ocupado y un fallo puntual en su rollback: el adaptador retuvo el token para limpiarlo, no notificó desde el alta incompleta y bloqueó cierre hasta la baja. Se reutilizó la carga y comprobación de desmapeo en ambos hosts. No se modifica la ABI de ningún ASI.

El primer build del host falló por C4389/C2220, comparación signed/unsigned en una aserción. Se tipó el esperado como uint32_t con /WX intacto. Win32 Release serial: CTest dirigido `vcp_consumer_host` y `vcp_compat_host` **2/2**, salida 0. Siguiente: ventanas repetidas de recursos y revalidación completa Release/Debug.

## Checkpoint 3 · Resunción y recursos del host

Se verifica que, después del reinicio, un nuevo tick crea un estado de la época actual y el dibujo vuelve a consumirlo. El host ejecuta un calentamiento de 12 ciclos y tres ventanas de 12 ciclos. Cada ciclo combina cinco DLL, órdenes alternos y proveedor con o sin mapa. Mide tiempo de pared, handles, memoria privada, working set y pico de compromiso tras retirar y desmapear todas las DLL. El criterio de handles se compara con la base calentada de ese proceso; se exigen bajas y desmapeos en cada ciclo. Las mediciones de memoria son observaciones, sin umbral artificial.

Win32 Release dirigido: host 1/1, salida 0. Handles 71/71/71/71, privada 1.052.672 bytes en las cuatro muestras. Siguiente: matriz completa Win32 Release y Debug contra el commit de código.
