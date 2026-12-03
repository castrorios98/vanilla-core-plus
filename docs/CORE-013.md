# CORE-013 · Protocolo pre-GTA versionado

## 1. Revisión y reproducción

Base `ef8f22e1625e72ee769e27333968c6f6da7fed87` (punta de CORE-RESILIENCE), que contiene COMPAT-012 `94aa1a4e30c802d83ee11385ec95e118bafc274f`. CORE-AUDIT-001 `7a74738fc2c2d87c2cbcd8076b31a807df00b35c` encontró ausente el protocolo local. En la base elegida, GitHub devuelve 404 para `docs/PROTOCOLO_VALIDACION_PRE_GTA.md`, mientras `main` sí devuelve el archivo (blob `d6fbfcd1f885d61405ecf41729987e8f6cf136b6`).

CORE-RESILIENCE verificó reinicio simulado y carga/descarga en host aislado (22/22 por configuración Win32); la corrida ASan Win32 predeterminada conservó un fallo del oráculo de memoria del host. COMPAT-012 conserva Traffic autónomo y la admisión nativa cerrada, pendiente de productor, aviso de reinicio y loader acreditados. Ese alcance queda fuera de esta corrección.

Entregable: versionar el protocolo vigente en la rama y añadir un control CTest. Validar archivo presente y ausencia deliberada en copia, luego Release/Debug Win32 x86 si está disponible. Todavía sin compilaciones.

## 2. Corrección y controles del protocolo

Candidato `c01a89853203989307b6555ec2645b406b7ea83b`. El protocolo restaurado coincide byte por byte con `main` y con el ancla histórica; CTest ejecuta `vcp_pre_gta_protocol`. Con CMake 3.31.6-msvc6 en una copia de control, el archivo presente dio salida 0, el archivo ausente dio 1 con el diagnóstico de ausencia y el archivo vacío dio 1 con el diagnóstico de archivo vacío. Se reconstruyó el árbol local `2e3316590c60bdb44882b9d8b5813b646e47eeb0` a partir del árbol verificado de CORE-RESILIENCE y los cinco blobs del diff remoto; la rama de GitHub conserva la referencia del candidato. La reserva Win32 x86 consta en [el Hub](https://github.com/castrorios98/vanilla-plus-hub/commit/4a127775090bd77a167ad6a836edeea0f9dc94ad). Compilación Release/Debug pendiente.

## 3. Primera matriz Win32 x86

`c01a89853203989307b6555ec2645b406b7ea83b`: compilación y CTest con salida 0 en Release y Debug, 23/23 por configuración (4,42 s y 4,39 s). Entorno: CMake 3.31.6-msvc6, MSVC 19.44.35230.0 y Windows SDK 10.0.26100.0. Se activó la suite de resiliencia. Siguiente paso: registrar también los rechazos en CTest para que se repitan desde el repositorio y volver a ejecutar la matriz bajo la reserva vigente.

## 4. Candidato validado

**SHA exacto probado:** `f9e27b1a3ecf559531c5ff21cdd12c174b01484c`. El árbol local reconstruido fue `324164adb8a39e991e13b723509e1037b2a35ba1`. La comparación con la base sólo muestra documentación y pruebas. Se reconfiguró y se recompiló de forma incremental en el mismo directorio Win32 de la primera matriz. La consulta de GitHub Actions para el SHA no devolvió ejecuciones de push.

| Win32 x86 | Compilación | CTest (incluida resiliencia) | SHA-256 de VanillaCorePlus.asi |
| --- | --- | --- | --- |
| Release | salida 0 | 24/24, salida 0, 1,94 s | `4c2941275ff132a3d3f81b8b94669fc2993ff1c3832bfeeab3cf923f7b8b9789` |
| Debug | salida 0 | 24/24, salida 0, 3,04 s | `e1d9c42a40347b96caffe2552156b03cb7102f06e67146b8887a620e8627de03` |

Los dos CTest del protocolo pasaron en ambas configuraciones. El primero lee el archivo versionado. El segundo exige salida 1 y diagnóstico distinto para la ausencia y el archivo vacío en fixtures del directorio de compilación. El host aislado también pasó la batería de carga/descarga y los controles de recursos de CORE-RESILIENCE. `dumpbin` confirmó PE32/i386 (`010B/014C`) y los tres exports de diagnóstico `InitializeASI`, `VcpGetBootstrapLog`, `VcpGetBootstrapStatus`. Dependencias directas Release: KERNEL32, MSVCP140, VCRUNTIME140 y contratos UCRT de runtime/heap. Debug: KERNEL32, MSVCP140D, VCRUNTIME140D y ucrtbased. Binarios fuera del juego.

Para reproducir desde el candidato con CMake 3.31.6-msvc6 y MSVC 19.44.35230.0:

```text
cmake -S . -B build-win32 -G "Visual Studio 17 2022" -A Win32 -DBUILD_TESTING=ON -DVCP_BUILD_ASI=ON -DVCP_BUILD_RESILIENCE_TESTS=ON
cmake --build build-win32 --config Release --parallel 2
ctest --test-dir build-win32 -C Release --output-on-failure --no-tests=error
cmake --build build-win32 --config Debug --parallel 2
ctest --test-dir build-win32 -C Debug --output-on-failure --no-tests=error
```

CORE-013 queda validado para la trazabilidad del protocolo. La admisión nativa sigue bloqueada por la evidencia exigida en COMPAT-012 y las puertas aplicables del protocolo. Validación en host aislado, sin acceso a GTA, sin CLI y sin merge. Rama lista para revisión.
