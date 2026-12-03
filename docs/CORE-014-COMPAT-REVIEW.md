# CORE-014 · Revisión COMPAT-012 y CORE-013

## Alcance

Revisión documental de COMPAT-012 y del candidato CORE-013 validado por Codex (SHA f9e27b1a3ecf559531c5ff21cdd12c174b01484c). No se modificó código funcional, no se compiló, no se ejecutó GTA y no se fusionaron ramas.

## Matriz de requisitos

| Requisito | Evidencia existente | Tipo | Bloqueo actual | Prueba necesaria |
| --- | --- | --- | --- | --- |
| Productor nativo acreditado | COMPAT-012 define el rol del productor cooperativo y el dispatcher de Traffic como titular operativo potencial. | Sintética/documental | No existe evidencia nativa que certifique identidad, propiedad operativa, cadena completa ni publicación real. | Evidencia nativa de proceso con productor identificado, SHA fijado, cadena observada y continuidad verificable. |
| Aviso de reinicio acreditado | COMPAT-012 especifica que el aviso debe provenir del titular cooperativo del sitio primario. | Sintética/documental | Emisor no identificado ni aprobado. No existe traza nativa de reinicio. | Traza nativa que cubra arranque, reinicio, reanudación, cambio de partida y recuperación de fallo. |
| Loader acreditado | CORE-013 valida protocolo, documentación y pruebas host Win32. | Sintética/host aislado | No hay acreditación nativa de loader exacto dentro del perfil admitido por COMPAT-012. | Inventario nativo de loader, módulos, SHAs y configuración efectiva vinculada a una instancia real. |
| Orden efectivo de la cadena | Diseño descrito en COMPAT-012. | Sintética/documental | No existe correlación observada de wrappers, callback, reinicio y publicación. | Traza cooperativa monotónica con entradas, salidas, destinos y orden efectivo. |
| Cobertura de rutas críticas | Definida en COMPAT-012. | Sintética/documental | Ninguna ruta acreditada en entorno nativo. | Evidencia de arranque, pausa, reanudación, reinicio, carga válida y recuperación de carga fallida. |

## Evidencia existente

### Sintética
- COMPAT-012 documenta requisitos de productor, reinicio, cadena y admisión.
- COMPAT-012 identifica explícitamente la falta de productor verificable y de emisor acreditado de reinicio.
- CORE-013 valida protocolo pre-GTA, documentación y matriz Win32 en host aislado.
- CORE-013 mantiene bloqueada la admisión nativa hasta disponer de productor, aviso de reinicio y loader acreditados.

### Nativa
- Ninguna evidencia nativa acreditada fue localizada en COMPAT-012 ni CORE-013.
- No se documenta observación autorizada de proceso real que cierre los bloqueos descritos.

## Conclusiones

1. Productor nativo: falta identificación operativa, fijación de versión, evidencia de propiedad y trazabilidad de publicación.
2. Aviso de reinicio: falta emisor cooperativo acreditado y evidencia de cobertura en todas las rutas requeridas.
3. Loader: falta acreditación del perfil exacto de módulos y configuración efectiva en una instancia observada.
4. CORE-013 no elimina ninguno de los bloqueos de admisión definidos en COMPAT-012; únicamente mejora trazabilidad documental y de protocolo.

## Estado

Admisión nativa: BLOQUEADA.
Motivo: ausencia de evidencia nativa suficiente para productor, reinicio y loader.
