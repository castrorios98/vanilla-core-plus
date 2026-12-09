# VIBE-CORE-050 — Integración nativa y compilación del diagnóstico de campo

**Issue:** [#55](https://github.com/castrorios98/vanilla-core-plus/issues/55)
**Rama:** `vibe/core-050` (base `beam/core-049` `0f67e35e413db0f1681e51a7d39fc815970319e2`)
**Estado:** CANDIDATO DE DIAGNÓSTICO PASIVO INTEGRADO Y COMPILADO (Win32 x86 MSVC Release y Debug). Acreditado contra el ejecutable real instalado por huella SHA-256. Sin hooks, sin escritura de memoria, sin teclas, sin ejecutar GTA. **No instalado automáticamente.**

## 1. Qué integra (reutilizando CORE-047/048/049, sin reinventar)

| Componente previo | Uso en CORE-050 |
|---|---|
| `DiagnosticsSession` + `FileLogSink` (CORE-048) | log acotado, por bloques, rotado; E/S fuera de la ruta de frames |
| `GtaDiagnosticsAdapter` (CORE-049) | puerta de acreditación y tabla de fuentes; `Prepared` con Streaming ReadOnly |
| `inspectHostExecutable` + `matchesFingerprint` | acreditación por huella exacta del ejecutable anfitrión |
| `SourceAvailability` / `StreamingView` (CORE-048) | contrato de fuente verificada |

Nuevo en CORE-050:

- `GtaNativeSourceProfile` + `sampleStreaming` (`include/vcp/gta_diagnostics_native.hpp`): fuente pasiva **real** de GTA SA 1.0 US — los dos contadores del presupuesto de streaming verificados en `docs/FREEBUFF-CORE-048.md` §3 (SAEncyclopedia C2): techo `0x008A5A80`, usado `0x008E4CB4`. Lectura de solo 4+4 bytes, dos veces por segundo, vía `NativeMemory` inyectado. **No se inventó ninguna dirección**: se usan exclusivamente las verificadas y quedan inutilizadas si la huella no coincide.
- `SelfImageReader`: lector de solo lectura de la imagen propia con `VirtualQuery` + SEH; falla cerrado ante cualquier página no legible. `write()` siempre devuelve `false`: el diagnóstico no escribe memoria jamás.
- `StreamingPressureTracker`: anomalía de presión sostenida de memoria de streaming (≥900‰ durante 4 muestras consecutivas), con cooldown de 5 min. Determinista y probado.
- `asi_entry.cpp`: cadena completa INI → parse → huella → acreditación → adaptador → hilo muestreador (2 Hz) → log acotado. Nuevos exports: `VcpGetDiagnosticsState`, `VcpGetNativeSourceProfileId`.
- Parser INI: sección `[HostBuild]` (`ProfileId` + `ExpectedSha256`, ambos obligatorios o la sección se rechaza). Validación añadida a `core_tests`.

## 2. Acreditación real verificada

El ejecutable instalado en `C:\Users\jotam\GTA-BuildCenter\BC008-GTA\gta_sa.exe` fue inspeccionado directamente:

- PE: machine `0x014C`, timestamp `0x427101CA`, image size `0x1177000` — build **1.0 US**.
- SHA-256: `1de2cd9805ddff5e2ed76d1f36414cfffcf3684aae3ddce703c5235096b347fa` (certutil, verificado).
- Ese digest es el que fija `[HostBuild] ExpectedSha256` en el INI entregado. Otro ejecutable (o el mismo modificado) queda `Blocked` y no se lee ni se registra nada.

## 3. Qué registra automáticamente (sin teclas ni intervención)

- Muestras `S` cada 2,5 s: bytes usados/techo de streaming y utilización ‰.
- Anomalía `A StreamingMemoryPressure` (inferida, comparación contra el presupuesto) cuando la utilización se mantiene ≥90 %.
- Cabecera de sesión `H` con perfil acreditado y resumen `summary` al cerrar.
- **No registrable todavía (documentado, no simulado):** microtirones y FPS requieren una fuente de tiempo por frame; en CORE-050 `FrameTime` queda `Unavailable`. Cualquier hook de frame (tick/present) necesita dirección verificada y autorización del propietario según el protocolo pre-GTA, así que **no se instaló ninguno** y no se fabrican incidentes de FPS.

## 4. Consumo de recursos y compatibilidad

- CPU: 1 hilo dormido 500 ms, ~10 lecturas de 4 bytes por segundo (despreciable).
- Disco: ~70 B/s en el peor caso; escritura por bloques cada 30 s; rotación 256 KiB + 1 copia; nada en la ruta de frames.
- RAM: buffers fijos (32 KiB sesión, 320 B rutas), sin asignación en el camino caliente.
- Mods: no instala hooks, no escribe memoria, no toca archivos del juego; convive con SilentPatch/CLEO/Modloader sin interferir. Los demás módulos de Core Plus permanecen `disabled` en el INI entregado.

## 5. C4127 (MSVC) sin debilitar pruebas

Las cuatro comprobaciones estructurales constantes de `suiteFootprint` (`tests/game_diagnostics_tests.cpp:699-702`) disparaban C4127 bajo `/W4 /WX`. Cada valor pasa ahora por un ayudante de identidad `runtimeValue()`: la aserción se evalúa igual en ejecución; no se omitió ni relajó ningún check. Las 174 comprobaciones de `vcp_diagnostics_tests` compilan y pasan en MSVC.

## 6. Resultados de pruebas (matriz real)

| Suite | Win32 x86 MSVC Release | Win32 x86 MSVC Debug |
|---|---|---|
| `ctest` completo (44 pruebas) | 42/44 | 42/44 |
| `vcp_diagnostics_tests` (CORE-047) | 174 checks, 0 fallos | igual |
| `vcp_diagnostics_session_tests` (CORE-048) | 47/47 | 47/47 |
| `vcp_gta_diagnostics_adapter_tests` (CORE-049) | 19/19 | 19/19 |
| `vcp_gta_diagnostics_native_tests` (nuevo) | 32/32 | 32/32 |
| `vcp_asi_diagnostics_host` (nuevo, extremo a extremo) | pasa | pasa |
| `vcp_core_tests` (con 13 checks nuevos de `[HostBuild]`) | pasa | pasa |

Fallos base reproducidos también en `0f67e35` (no introducidos por CORE-050): `vcp_hook_ownership_host`, `vcp_traffic_passive_host` (MSVC). Las 174+47+19 comprobaciones previas quedan preservadas.

Prueba de integración acreditada (`vcp_asi_diagnostics_host`): la ASI real se carga en un anfitrión sintético, acredita el ejecutable por digest, arranca el muestreo pasivo (`Sampling`), escribe el log con cabecera y cierra limpio con resumen de sesión. Sin GTA, sin hooks.

## 7. Entregables y SHA-256

| Archivo | SHA-256 |
|---|---|
| `VanillaCorePlus.asi` (Win32 x86 Release) | `fbace70beb8b4742079cf83388f872017093b826ea846624b1242862788a03b2` |
| `VanillaCorePlus.asi` (Win32 x86 Debug, solo desarrollo) | `d5a83a44d012c33869c081337fef69eeb326cebe7247a8e9f5b625e88ac67d02` |
| `VanillaCorePlus.ini` | `2f6a2b7fc8914f130e2ac145e945420a3dba1b6b86bc6556e420ca23554cfd72` |
| `gta_sa.exe` acreditado (instalación local) | `1de2cd9805ddff5e2ed76d1f36414cfffcf3684aae3ddce703c5235096b347fa` |

## 8. Instalación (reversible, manual)

1. Copia `VanillaCorePlus.asi` y `VanillaCorePlus.ini` a la carpeta del juego (donde está `gta_sa.exe`; se requiere ASI Loader ya presente en esta instalación).
2. Si tu `gta_sa.exe` no es el acreditado: `certutil -hashfile gta_sa.exe SHA256` y sustituye `ExpectedSha256`. Un digest distinto deja el diagnóstico apagado.
3. (Opcional) verifica el estado con el export `VcpGetDiagnosticsState` (3 = muestreando).

## 9. Desinstalación

Borrar `VanillaCorePlus.asi` y `VanillaCorePlus.ini`, y opcionalmente la carpeta `VcpDiagnostics\`. No queda ningún otro cambio: sin hooks, sin escrituras de memoria, sin claves de registro.

## 10. Ubicación de los logs

`<carpeta del juego>\VcpDiagnostics\diagnostics.log` (+ `diagnostics.log.1` tras rotación). Formato: `H` cabecera, `S` muestras, `A` anomalías, `summary` cierre.

## 11. Límites honestos

- Sin medición de FPS/microtirones en GTA: falta una fuente de frame acreditada (hook tick/present) que exige decisión y autorización del propietario; el adaptador queda preparado para recibirla.
- No se ejecutó GTA (prohibido por la tarea y el protocolo). La acreditación en proceso real queda pendiente de la primera prueba pasiva autorizada.
- Sin afirmación de causalidad: las anomalías registradas son comparaciones contra umbrales configurados.
