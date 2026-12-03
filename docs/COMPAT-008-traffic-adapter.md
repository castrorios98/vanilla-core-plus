# COMPAT-008 · Propiedad del callback de Traffic AI

## Checkpoint 0. Inicio

Base exacta COMPAT-007 `b82da2cf8a0edbbd09e4e0d7f39594c6a614144a` y rama `codex/compat-008-traffic-adapter` verificadas. Se leyeron AGENTS, WORKFLOW, TASKS, PROJECTS y el protocolo pre-GTA. Se revisará el sampler D3 vigente y se desarrollará un adaptador de host para transferencia de propiedad, reinicio y referencias. El turno figura libre y se reservará antes de compilar. Sin ejecución nueva, GTA, instalaciones, D4 ni merge.

## Checkpoint 1. Auditoría de D3 y contrato de propiedad

Se verificó la rama Traffic `revision/nucleo-numerico` en `a97160a6a73595e4d0c4ab8f8ffdea25aaf2cc8b`. En [passive.cpp](https://github.com/castrorios98/trafico-ia/blob/a97160a6a73595e4d0c4ab8f8ffdea25aaf2cc8b/src/diagnostic/passive.cpp), el constructor comprueba la versión 1.0 US y el encabezado antes de registrar `sample` en `gameProcessEvent`. El sampler obtiene el pool en cada llamada, recorre hasta ocho slots y conserva cursor, acumuladores y cadencia de informe de 300 invocaciones válidas. No registra un reset D3. El escritor formato 2 tiene secuencia, marcador final y contadores de pérdidas, y usa disco en el diagnóstico nativo por ventana. Las ramas posteriores consultadas sólo cambian lectores offline, pruebas o documentación. No se cambia Traffic.

El piloto COMPAT-007 seleccionaba rutas fijas por escenario. No resolvía una transferencia dentro de un mismo frame ni relacionaba la época local de Core con el reloj nativo. La ABI 1.1 expone época y secuencia del proveedor, pero no un ID canónico de frame nativo. El host entregará esa correlación de forma explícita. Se probará una sola ranura de frame consumida antes de invocar el sampler, un proveedor conocido y cooperativo, y una ruta autónoma desde el callback ya existente cuando se confirme la baja o no haya proveedor compatible. Durante una baja incompleta se preservan tokens y se suspende la entrega para impedir duplicados o referencias invalidas. Un reinicio correlacionado invalida el frame abierto y los avisos retrasados. El adaptador no reinicia los contadores ni el escritor D3.

El diagnóstico nativo queda intacto. Se utilizarán geometría y escritor portables exactos con una entrada sintética y un sink fijo para comprobar continuidad sin GTA. Queda pendiente el punto nativo que asigna el ID común y su orden real con Plugin-SDK. Todavía no se ejecutaron pruebas.

## Checkpoint 2. Adaptador, host y reserva

El adaptador Win32 de prueba negocia Core, tick y reinicio mediante ABI 1.1. Abre una única ranura para la clave canónica del host y sólo acepta el sello Core asociado. La ruta autónoma usa el callback existente simulado y comparte la misma marca de consumo. Es posible cambiar de propietario entre llamadas del mismo frame sin repetir el sampler. Core silencioso conserva la propiedad hasta confirmar la baja. El fallo parcial pone ambos caminos en espera con los tokens pendientes. Tras la baja puede procesarse un aviso nativo ya recibido si ese frame sigue abierto y no se ha consumido. El reinicio exige correlación, admite Core o aviso nativo primero e invalida la ranura anterior. Un reinicio Core sin correlación suspende el procesamiento hasta anunciar un mundo verificable. No se guardan punteros de vehículo, pool ni payload ABI.

`vcp_traffic_frame_adapter_host` es opt-in. Copiar `src/core/window_log.hpp` y `src/core/geometric_candidate.hpp` de `a97160a6a73595e4d0c4ab8f8ffdea25aaf2cc8b` a una carpeta local conservando sus rutas. Configurar `-A Win32 -DBUILD_TESTING=ON -DVCP_BUILD_ASI=OFF -DVCP_TRAFFIC_D3_ROOT=<carpeta>`. Se verificaron por blobs `14b7ce591c9af6e093daf87f5c6cdd360eb95183` y `c251a97f7ea209c02fde34941e7780074cd7157a`. CMake valida SHA-256 LF sin descargar ni incluir fuentes privadas en el commit.

Los casos preparados comparan la salida del escritor real en memoria a partir de 1.200 muestras sintéticas con y sin cambios de propietario. Incluyen pérdida de proveedor, recuperación, reinicio duplicado, sello incorrecto y aviso de frame caducado. Las ventanas de medida aíslan el arbitraje con un sampler contador. Sin resultados ejecutados todavía. Turno reservado para Release y Debug, un solo job.

## Checkpoint 3. Compatibilidad C++17

La prueba de configuración confirmó 15 pruebas por defecto y 16 al habilitar el host opt-in. La primera orden se corrigió antes de ejecutar CMake por comillas en el filtro PowerShell. La compilación Release luego detectó `C7589` y `C2676` porque la comparación de frame usaba la sintaxis de operadores predeterminados C++20. Se reemplazó por una comparación explícita de mundo y número, conservando C++17. Sin ejecuciones CTest todavía. El turno sigue reservado para recompilar las dos configuraciones.

## Checkpoint 4. Correlación ligada al proveedor

El repaso de relevo detectó un riesgo estático: dos generaciones pueden emitir el mismo par época/secuencia. El sello esperado incluye ahora la generación negociada, además de época y secuencia. Un sello de proveedor anterior queda inválido aunque sus demás campos coincidan con una entrega vigente. El host incluye ese caso con Core activo y mantiene los controles de reinicios en ambos órdenes, reinicio sin correlación, rechazo de frame viejo y baja parcial. Todavía sin nueva ejecución.
