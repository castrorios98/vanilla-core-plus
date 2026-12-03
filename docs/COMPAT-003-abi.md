# COMPAT-003 · Contrato C Win32 y ciclo de vida

## Checkpoint 0 · Base y diseño

[Hub #3](https://github.com/castrorios98/vanilla-plus-hub/issues/3). Base probada `668051bd506ad3a612c0c9035189e2c43394e6f7`, rama `codex/compat-003-abi`. Se revisaron reglas del proyecto/Hub y protocolo pre-GTA, los fixtures v3 y el informe COMPAT-002. El cambio posterior de la rama previa es sólo documental. Se conservará el fixture anterior. La ABI candidata separará una tabla fija residente de direcciones y contextos de proveedores que pueden caducar. Descubrimiento no global, negociación y generación por valor, altas/bajas tipadas, detach cooperativo, validación del layout desde C y C++. El adaptador de referencia reutilizará el coordinador sintético. Ningún ASI o hook de juego. Aún sin código ni pruebas nuevos.

## Checkpoint 1 · Layout v1 fijado

Cabecera C Win32 i386 con cdecl, packing local restaurado, tipos de anchura fija, campos/unidades explícitos y controles de tamaños/offsets en C y C++. Tabla v1.0 de 28 bytes, descripción de proveedor y evento de 24, token de 16 y petición de 32. El token cruza por puntero; el proveedor se describe sólo por valor. No hay trace/snapshot públicos. El compilador C se habilita sólo para pruebas Win32 x86. Se mantiene el fixture v3 anterior.

MSVC x86 Release, pruebas dirigidas `vcp_abi_layout_c` y `vcp_abi_layout_cpp`: **2/2**, salida 0. C verificó también que el include restaura el packing del llamador. Siguiente: gateway residente y retiro seguro.

## Checkpoint 2 · Gateway residente y ciclo de vida

El gateway de referencia vive en el host y entrega una tabla copiada, sin puntero al proveedor. Descubrimiento de cero/un proveedor o ambigüedad; requeridos no disponibles fallan, opcionales desconocidos se ignoran. Las llamadas validan prefijos/espacio de salida, generación y sitio; salidas quedan intactas ante errores. La reserva del coordinador se conserva. La baja sólo se habilita en hilo propietario fuera de callbacks; la retirada del proveedor exige que no haya suscripciones. La búsqueda de tokens antiguos consulta la generación antes de resolver un puntero interno. No hay asignación, E/S ni ordenación por fotograma.

Release Win32 2/2 dirigido (`vcp_abi_gateway_tests` y regresión del coordinador), salida 0. Se verificaron versión/tamaño/capacidades, colas ampliadas sin sobrescritura, ambigüedad, duplicado, reentrada, hilo equivocado y conflicto persistente. El test retiró el proveedor antes de liberar la memoria de su objeto y luego recibió STA​LE desde la tabla residente sin acceder a esa memoria; también probó reemplazo por generación superior. Falta conectar DLL C y C++ separadas y probar alta parcial/reintento dinámicos.

## Checkpoint 3. Interoperabilidad binaria

Se cargaron dos DLL compiladas por separado, en C11 y C++. El host resolvió `VanillaPlus_QueryAbi` con `GetProcAddress` y verificó ambos órdenes de carga, la entrega por ID, el reinicio, la retirada previa a la descarga y el rechazo del token antiguo. Un fallo inyectado durante la compensación de un registro parcial dejó el callback inerte y bloqueó la retirada del proveedor hasta reintentar. CTest dirigido en MSVC x86 Release con `VCP_BUILD_ASI=OFF` dio **2/2**, código 0.

No se encontró otro compilador Win32 en PATH ni en las ubicaciones conocidas de Visual Studio o LLVM. La validación cruzada queda pendiente.
