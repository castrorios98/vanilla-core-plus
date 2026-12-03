# CORE-013 · Protocolo pre-GTA versionado

## 1. Revisión y reproducción

Base `ef8f22e1625e72ee769e27333968c6f6da7fed87` (punta de CORE-RESILIENCE), que contiene COMPAT-012 `94aa1a4e30c802d83ee11385ec95e118bafc274f`. CORE-AUDIT-001 `7a74738fc2c2d87c2cbcd8076b31a807df00b35c` encontró ausente el protocolo local. En la base elegida, GitHub devuelve 404 para `docs/PROTOCOLO_VALIDACION_PRE_GTA.md`, mientras `main` sí devuelve el archivo (blob `d6fbfcd1f885d61405ecf41729987e8f6cf136b6`).

CORE-RESILIENCE verificó reinicio simulado y carga/descarga en host aislado (22/22 por configuración Win32); la corrida ASan Win32 predeterminada conservó un fallo del oráculo de memoria del host. COMPAT-012 conserva Traffic autónomo y la admisión nativa cerrada, pendiente de productor, aviso de reinicio y loader acreditados. Ese alcance queda fuera de esta corrección.

Entregable: versionar el protocolo vigente en la rama y añadir un control CTest. Validar archivo presente y ausencia deliberada en copia, luego Release/Debug Win32 x86 si está disponible. Todavía sin compilaciones.

## 2. Corrección y controles del protocolo

Candidato `c01a89853203989307b6555ec2645b406b7ea83b`. El protocolo restaurado coincide byte por byte con `main` y con el ancla histórica; CTest ejecuta `vcp_pre_gta_protocol`. Con CMake 3.31.6-msvc6 en una copia de control, el archivo presente dio salida 0, el archivo ausente dio 1 con el diagnóstico de ausencia y el archivo vacío dio 1 con el diagnóstico de archivo vacío. Se reconstruyó el árbol local `2e3316590c60bdb44882b9d8b5813b646e47eeb0` a partir del árbol verificado de CORE-RESILIENCE y los cinco blobs del diff remoto; la rama de GitHub conserva la referencia del candidato. La reserva Win32 x86 consta en [el Hub](https://github.com/castrorios98/vanilla-plus-hub/commit/4a127775090bd77a167ad6a836edeea0f9dc94ad). Compilación Release/Debug pendiente.

## 3. Primera matriz Win32 x86

`c01a89853203989307b6555ec2645b406b7ea83b`: compilación y CTest con salida 0 en Release y Debug, 23/23 por configuración (4,42 s y 4,39 s). Entorno: CMake 3.31.6-msvc6, MSVC 19.44.35230.0 y Windows SDK 10.0.26100.0. Se activó la suite de resiliencia. Siguiente paso: registrar también los rechazos en CTest para que se repitan desde el repositorio y volver a ejecutar la matriz bajo la reserva vigente.
