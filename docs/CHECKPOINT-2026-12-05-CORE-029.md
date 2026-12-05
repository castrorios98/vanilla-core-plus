# Checkpoint CORE-029 — 2026-12-05

Rama `freebuff/core-029`, desde `ebf5077` (CORE-028). Sin merge a `main`.

## Commits

| Bloque | Commit | Contenido | Pruebas |
| --- | --- | --- | --- |
| 1 | `29c6462` | `STREAM-001`: cola de precarga priorizada, topes por frame y tiempo, dedup/cancelación, descarga por presión; claves `[Streaming]`; INI; doc. | `vcp_stream001_tests`: **926** comprobaciones, 0 fallos. |
| 2 | ver `git log` | `NATIVE-001`: admisión por acreditación y huella, verificación de bytes, propiedad por rango, rollback que no pisa cambios ajenos; `PatchRegistry::release`. | `vcp_native001_tests`: **72**. |
| 3 | ver `git log` | `VIGIL-001`: pacer de frame con reparto espera/giro y sobrepaso aprendido; `AIM-001`: sensibilidad vertical por aspecto; claves `[FrameRate]`. | **99** + **55**. |

## Verificación global ejecutada

```text
cmake -S . -B build/wsl -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release   -> 0
cmake --build build/wsl -j4                                              -> 0
ctest --test-dir build/wsl -C Release --output-on-failure                -> 21/21
```

## Bloqueos registrados

1. **Sin perfil acreditado**: no hay huella verificada del ejecutable 1.0 US, así que no existe ningún adaptador nativo activo ni dirección de parche. `NATIVE-001` queda como contrato, no como hook.
2. **Sin Windows x86**: el host solo tiene WSL x86-64 con g++ 13.3.0. No se compiló el ASI ni el adaptador `VirtualProtect`.
3. **Proper Streaming es cerrado y sin licencia**: cero reutilización; solo se implementaron mecanismos descritos públicamente, sin afirmar paridad.
4. **Sin GTA**: nada validado en juego; sin mediciones de HDD, GPU ni RAM reales.
5. **Project2DFX (GPL-3.0) y SkyGfx (sin licencia)**: sin reutilización de código.

## Próximos pasos

1. Verificar la huella del ejecutable autorizado y los bytes de los sitios candidatos; implementar el adaptador Win32 con un binding por sitio.
2. Conectar `STREAM-001` a `CStreaming` y medir frametimes y "agujeros azules" en HDD.
3. Instalar Build Tools x86 y compilar el ASI en Debug y Release.
4. Ampliar AIM-001/VIGIL-001 solo con evidencia del ejecutable, no por lista de deseos.
