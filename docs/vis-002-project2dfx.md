# VIS-002: Project2DFX distant-traffic investigation

## Scope and evidence

This is a read-only source investigation for [VIS-002](https://github.com/castrorios98/vanilla-core-plus/issues/7), linked to [VIS-001](https://github.com/castrorios98/vanilla-core-plus/issues/2), based on Project2DFX commit [`0d16c6bb155f4a5fee55f9e82d03c9f343db2324`](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX/tree/0d16c6bb155f4a5fee55f9e82d03c9f343db2324). It changes no game code, memory, alpha values, mods, or user settings.

The Hub records that, as of 2026-12-01, the owner's installation has no traffic mods, including Real Traffic Fix. That does not establish whether Project2DFX (`SALodLights.asi`) or other graphics/LOD/streaming plugins are installed. No local installation inventory, matching screenshots, or in-game captures were available, so no cause is attributed to Vanilla Core Plus or any other mod.

## Verified Project2DFX behavior

- `settings/SALodLights.json` defines the actual setting ID `LIGHTS.DistantTraffic`, default `2`: `0` Off, `1` Lights, `2` Vehicles. The matching English labels are in `settings/SALodLights.en.json`.
- `source/ComVars.ixx` clamps this value to 0–2 and documents `0` off, `1` lights only, `2` vehicles and boats. Its settings integration stores a plugin `.cfg` next to the ASI; it is not safe to assume a legacy `.ini` filename. If the installed module is named `SALodLights.asi`, inspect the adjacent `SALodLights.cfg` or use the plugin's ASI Settings UI.
- With the setting above zero, `source/SALodLights/dllmain.cpp` calls `UpdateDistantCarImpostors` and `RenderDistantCarImpostors`. `source/SALodLights/DistantCars.ixx` builds a separate `DistantTraffic::Simulation` from loaded vehicle path nodes and lane links, then renders those distant impostors. They are not evidence that native, nearby GTA traffic was extended or changed.
- The distant render code gathers the real vehicle pool and multiplies each impostor's fade by `realCars.Fade(...)`; it also fades by distance and camera FOV. This is a deliberate handoff near actual cars, not a global transparency setting.
- The same settings schema separates `DISTANCE.ViewDistance` (extra far clip/fog reach), `DISTANCE.DrawDistance` (objects and LODs), and `DISTANCE.DetailDistance` (small objects/vegetation). `ReadSettings` caps these when Open Limit Adjuster is absent. Rain and fog also reduce the distant simulation's density. These variables must not be changed during the first traffic A/B test.

Pinned source references:

- [Setting schema](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX/blob/0d16c6bb155f4a5fee55f9e82d03c9f343db2324/settings/SALodLights.json)
- [Setting application and Open Limit Adjuster caps](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX/blob/0d16c6bb155f4a5fee55f9e82d03c9f343db2324/source/ComVars.ixx)
- [Update/render hooks](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX/blob/0d16c6bb155f4a5fee55f9e82d03c9f343db2324/source/SALodLights/dllmain.cpp)
- [Path-based distant simulation, real-car fade, and impostor rendering](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX/blob/0d16c6bb155f4a5fee55f9e82d03c9f343db2324/source/SALodLights/DistantCars.ixx)

## Reversible visual A/B protocol

Do not install or remove mods. First record whether `SALodLights.asi` is present, its version, the adjacent `.cfg` value for `LIGHTS.DistantTraffic`, and the active graphics/LOD/streaming plugins. Keep all other files and settings unchanged.

1. Use the same save and fixed camera position/FOV for both captures. Record the location, in-game time, weather/fog, resolution, frame-rate cap, Project2DFX version, and current setting. Capture at least three repeats of the reported distant-vehicle scene at the existing configuration.
2. If the existing value is `2`, back up the `.cfg`, change only `LIGHTS.DistantTraffic` from `2` to `1`, fully restart the game, and repeat the same captures. This compares vehicles against lights-only while leaving Project2DFX installed. Restore the exact original value and verify it after the test.
3. If the existing value is `1`, Project2DFX's distant vehicle models are already disabled by that setting; do not change unrelated distance/fog/streaming values. If it is `0`, its distant-traffic feature is currently off. A `2`-versus-`1` positive-control test is optional and should be done only with the owner's approval because it deliberately enables distant vehicles.
4. Compare silhouettes and motion separately from head/tail lights, and note pop-in, fade near real vehicles, and scene-to-scene repeatability. Do not infer native traffic behavior from distant impostors alone.

If vehicles disappear at `1` while lights remain, the result is consistent with Project2DFX distant vehicle impostors contributing in that scene; it is not proof of a broader incompatibility. If the symptom remains, this source path is not supported as its explanation; inspect the recorded active graphics/LOD/streaming mods, native LOD/streaming, and weather/fog without changing multiple variables at once.

## Blockers and next step

The source behavior and a reversible test are established, but the owner's Project2DFX presence/version/configuration, symptom location, matched captures, and repeatability are unknown. No in-game A/B has been run. Read-only runtime instrumentation remains deferred: BOOT-001 has no approved GTA fingerprint, and this work adds no hooks or memory reads. See [PERF-001](https://github.com/castrorios98/vanilla-core-plus/issues/4) for the separate performance baseline; no performance claim is made here.
