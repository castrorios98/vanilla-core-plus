# COMPAT-003 · Contrato C Win32 y ciclo de vida

## Checkpoint 0 · Base y diseño

[Hub #3](https://github.com/castrorios98/vanilla-plus-hub/issues/3). Base probada `668051bd506ad3a612c0c9035189e2c43394e6f7`, rama `codex/compat-003-abi`. Se revisaron reglas del proyecto/Hub y protocolo pre-GTA, los fixtures v3 y el informe COMPAT-002. El cambio posterior de la rama previa es sólo documental. Se conservará el fixture anterior. La ABI candidata separará una tabla fija residente de direcciones y contextos de proveedores que pueden caducar. Descubrimiento no global, negociación y generación por valor, altas/bajas tipadas, detach cooperativo, validación del layout desde C y C++. El adaptador de referencia reutilizará el coordinador sintético. Ningún ASI o hook de juego. Aún sin código ni pruebas nuevos.
