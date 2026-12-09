# FREEBUFF-CORE-049 — Adaptador pasivo GTA y candidato de diagnóstico de campo

**Issue:** [#54](https://github.com/castrorios98/vanilla-core-plus/issues/54)
**Rama:** `beam/core-049`
**Base:** `freebuff/core-048` `3acebf9461be4a1434d283685eb41179be826a11`
**Estado:** CANDIDATO PORTABLE verificado en host Win32 x86 (MSVC) y WSL GCC. Sin hooks, sin lectura de memoria del juego, sin instalación, sin merge.

## 1. Qué añade respecto a CORE-048

- `GtaDiagnosticsAdapter`: adaptador pasivo que une la configuración INI, la puerta de acreditación, la tabla de fuentes y `DiagnosticsSession`.
- El camino de frame solo convierte valores entregados por el llamante en `FrameObservation`; no lee memoria del juego, no abre archivos en el frame y no instala nada.
- Detección de tirones aislados: `SpikeRepeats` acepta 1, de modo que un solo frame >= `SpikeMillis` genera `FrametimeSpikes`. El valor por defecto sigue en 3 para no cambiar el comportamiento previo.
- Contexto del jugador, posición, pausa y transiciones se propagan a la ventana capturada; los frames con contexto no votan.
- Streaming/memoria se rellenan solo desde `StreamingView` verificada; el resto sigue no observable.
- Nueva suite `vcp_gta_diagnostics_adapter_tests` (19 comprobaciones).

## 2. Fuentes y disponibilidad

| Grupo | Estado por defecto | Condición para observar |
| --- | --- | --- |
| Frametime | read_only | reloj del llamante |
| Streaming / Memory | unavailable | `StreamingView.valid` |
| Limits / IoWait / Lights / Content | unavailable | fuente acreditada o módulo cooperativo |
| Posición | opcional | `position_known` del llamante |

No se inventan direcciones ni contadores. Sin fuente acreditada el adaptador queda `Blocked` y no observa.

## 3. Puerta de acreditación

- `ModuleMode::Disabled` -> `Disabled`, sin sesión.
- Sin acreditación válida -> `Blocked`, sin sesión.
- Con acreditación y modo diagnóstico/activo -> `Prepared`, sesión configurada solo si `[GameDiagnostics] Enabled=1`.

## 4. Escritura eficiente

Se reutiliza `DiagnosticsSession`: buffer fijo de 32 KiB, escritura por bloques, rotación acotada, vaciado cada 5 s o al cerrar una ventana de captura. El adaptador no añade E/S por frame.

## 5. Compatibilidad

El adaptador no modifica el comportamiento de otros módulos ni instala hooks. Coexiste con los mods instalados porque solo observa cuando el llamante entrega medidas. El ASI sigue inerte (`asi_entry.cpp` no llama al adaptador); la activación requiere la puerta pre-GTA.

## 6. Pruebas

- `vcp_gta_diagnostics_adapter_tests`: 19 comprobaciones, 0 fallos.
- `vcp_diagnostics_session_tests`: 47/47.
- `vcp_diagnostics_tests`: 174/174.
- `ctest` WSL GCC 13.3 Release: 26/26.
- Win32 x86 MSVC Release: compilación completa del árbol y ejecución de `vcp_gta_diagnostics_adapter_tests` y `vcp_diagnostics_session_tests` (0 fallos). `vcp_diagnostics_tests` no compila en MSVC por C4127 preexistente en su propio código de prueba; no se tocó.

## 7. Límites

- Sin fuente nativa acreditada: no hay medición en GTA.
- Sin activación en el ASI ni en `asi_entry.cpp`.
- Sin medición en HDD real.
- Sin afirmación de causalidad.

## 8. SHA-256

```
6a227b05a73c63a9d42e4e2720f90886a2a092074f99e31b612ae986d46a64fb  include/vcp/gta_diagnostics_adapter.hpp
bbb041a5a5f3b568230459de5b86f04c48344ccebbef07a03b30b456a0a43389  src/gta_diagnostics_adapter.cpp
13e5535a99a128c2c5870d0445086bcd06a2fa7c6b9ba27ee68490b7fe7eca9b  tests/gta_diagnostics_adapter_tests.cpp
87f47aa509054825351d4c986771ae8dc23654416b52e9e9c795f51cba5be022  CMakeLists.txt
263bc4df43c4f8dfbbc360ffe33963cb80bc1129a93325c00cc5864df9630ea2  README.md
```