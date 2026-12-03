# COMPAT-008 · Propiedad del callback de Traffic AI

## Checkpoint 0. Inicio

Base exacta COMPAT-007 `b82da2cf8a0edbbd09e4e0d7f39594c6a614144a` y rama `codex/compat-008-traffic-adapter` verificadas. Se leyeron AGENTS, WORKFLOW, TASKS, PROJECTS y el protocolo pre-GTA. Se revisará el sampler D3 vigente y se desarrollará un adaptador de host para transferencia de propiedad, reinicio y referencias. El turno figura libre y se reservará antes de compilar. Sin ejecución nueva, GTA, instalaciones, D4 ni merge.

## Checkpoint 1. Auditoría de D3 y contrato de propiedad

Se verificó la rama Traffic `revision/nucleo-numerico` en `a97160a6a73595e4d0c4ab8f8ffdea25aaf2cc8b`. En [passive.cpp](https://github.com/castrorios98/trafico-ia/blob/a97160a6a73595e4d0c4ab8f8ffdea25aaf2cc8b/src/diagnostic/passive.cpp), el constructor comprueba la versión 1.0 US y el encabezado antes de registrar `sample` en `gameProcessEvent`. El sampler obtiene el pool en cada llamada, recorre hasta ocho slots y conserva cursor, acumuladores y cadencia de informe de 300 invocaciones válidas. No registra un reset D3. El escritor formato 2 tiene secuencia, marcador final y contadores de pérdidas, y usa disco en el diagnóstico nativo por ventana. Las ramas posteriores consultadas sólo cambian lectores offline, pruebas o documentación. No se cambia Traffic.

El piloto COMPAT-007 seleccionaba rutas fijas por escenario. No resolvía una transferencia dentro de un mismo frame ni relacionaba la época local de Core con el reloj nativo. La ABI 1.1 expone época y secuencia del proveedor, pero no un ID canónico de frame nativo. El host entregará esa correlación de forma explícita. Se probará una sola ranura de frame consumida antes de invocar el sampler, un proveedor conocido y cooperativo, y una ruta autónoma desde el callback ya existente cuando se confirme la baja o no haya proveedor compatible. Durante una baja incompleta se preservan tokens y se suspende la entrega para impedir duplicados o referencias invalidas. Un reinicio correlacionado invalida el frame abierto y los avisos retrasados. El adaptador no reinicia los contadores ni el escritor D3.

El diagnóstico nativo queda intacto. Se utilizarán geometría y escritor portables exactos con una entrada sintética y un sink fijo para comprobar continuidad sin GTA. Queda pendiente el punto nativo que asigna el ID común y su orden real con Plugin-SDK. Todavía no se ejecutaron pruebas.
