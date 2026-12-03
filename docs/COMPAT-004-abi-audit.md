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

## Checkpoint 1 - Evidencia de ABI y pruebas dirigidas

Fecha de la sesión: 2026-12-02.

Base comprobada: `52ec14bb2c7b5f2492c4fce0fcf95bbc18ec6dbe`.
Herramienta disponible: MSVC 19.44.35230, Visual Studio 2022 BuildTools, Win32
x86, CMake de Visual Studio. CMake, CL y los recursos ya estaban disponibles;
no se instalaron dependencias.

Ejecución Release sin ASI:

- `vcp_tick_tests`: PASS
- `vcp_abi_layout_c`: PASS
- `vcp_abi_layout_cpp`: PASS
- `vcp_abi_gateway_tests`: PASS
- `vcp_abi_host`: PASS

Resultado dirigido: 5/5, 0 fallos. También se confirmó que la implementación
auditable está en pruebas sintéticas y que `VCP_BUILD_ASI=OFF` excluye el ASI
de producción.

No se encontró GCC, Clang ni otro compilador alternativo en PATH o en las
ubicaciones conocidas. La validación cruzada de otro compilador queda pendiente,
sin instalación realizada.

## Hallazgos

**BLOQUEANTE NINGUNO CONFIRMADO**

No se reprodujeron defectos confirmados de layout, callbacks, stale handles,
duel of unload, generación o reentrada en la cobertura ejecutada.

**H-1 - Identidad central ausente (compatibilidad)**

La ABI v1 identifica proveedores por generación y capacidades, no por una
identidad estable del proyecto. Los consumidores sintéticos usan perfiles locales
de prueba (`traffic`, `gas`, `gps`, `police`, `owner`) y no existe todavía un
catálogo público único para los ocho proyectos. Esto impide distinguir
un proveedor homónimo o incompatible sólo por capacidades.

**H-2 - Contrato público de callbacks incompleto (diseño)**

La implementación marca callbacks internos como `noexcept` y bloquea reentrada,
retiro y unload por despacho desde el mismo gateway, pero la cabecera pública
no fija explícitamente todas las reglas: no lanzar, callback no bloqueante,
retirada sólo en hilo propietario, no liberar el DLL desde el callback y
compatibilidad de userdata. Sin esta cláusula, cada consumidor puede definir
semántica diferente pese a layouts iguales.

**H-3 - Retirada cooperativa y detección de 64 bits (residual)**

Los 64 bits de generación y serial son monotónicos dentro del proceso y hacen
fallar cerrado ante desajustes. No existe política escrita para rollover completo
de `uint64_t`; dado que la mejora no debe reutilizar valores, el proceso debería
invalidar proveedores antes de wrap. La prueba no puede alcanzar ese caso sin
acelerador artificial.

**H-4 - Presión lineal limitada (sin defecto confirmado)**

Discovery consulta hasta 4 proveedores, subscriptions hasta 64 filas y tick
hasta 16 callbacks por un provider; no hay asignación ni ordenación en la ruta
de publicación. Los escaneos son constantes por límites v1, pero no se midió
coste por callback en CPU ni 30 FPS real.

## Contraste de revisión

La auditoría previa COMPAT-003 informó 13/13 Release/Debug Win32 y host DLL
separadas C/C++, con validación cruzada pendiente. COMPAT-004 confirma
independientemente 5/5 controles dirigidos en base posterior `52ec14b`.
No se encontró contradicción entre el informe previo y el código/ejecución local;
no se atribuyen propiedades GTA ni de rendimiento real que no se hayan medido.

## Riesgos residuales

- No hay prueba de carga/descarga real del ASI de producción.
- No hay medición real de 30 FPS, ni inferencia desde `Tick`.
- No hay prueba de otro compilador disponible.
- No hay adopción productiva ni activación automática de Traffic.
- No se instalaron ASI ni se accedió a GTA.
