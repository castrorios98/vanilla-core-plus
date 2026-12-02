# VIS-002: Project2DFX distant-traffic investigation

## Scope and evidence

This is a read-only source investigation for [VIS-002](https://github.com/castrorios98/vanilla-core-plus/issues/7), linked to [VIS-001](https://github.com/castrorios98/vanilla-core-plus/issues/2), based on Project2DFX commit [`0d16c6bb155f4a5fee55f9e82d03c9f343db2324`](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX/tree/0d16c6bb155f4a5fee55f9e82d03c9f343db2324). It changes no game code, memory, alpha values, mods, or user settings.

## Owner-reported installation and symptom

The owner reports `SALodLights.asi` and its adjacent `SALodLights.cfg` are installed; the ASI file date is 2026-11-14, but its exact version is unknown. The reported current `LIGHTS.DistantTraffic` value is `2` (Vehicles). Other reported settings are `DISTANCE.ViewDistance=1000`, `DrawDistance=2.5`, `DetailDistance=2`, `ShadowDistance=4.0`, `LIGHTS.DistantLights=1`, `DistantLightShadows=1`, `Searchlights=1`, and `LightSize=1`.

The reported scene is a commercial area of Los Santos near The Well Stacked Pizza Co. and Reece's Hair Facial Studio, at in-game times 04:54 and 05:15. The player was riding a BMX in third person at 1920x1080 and 30 FPS; FOV and fog are unconfirmed, with no visible rain. The reported symptom is distant vehicles that look blurry, semi-transparent, and nearly invisible while buildings, streets, traffic lights, and streetlights remain visible. Reproducibility is not yet established.

The owner reports Open Limit Adjuster, MixSets, Proper Streaming, Framerate Vigilante, SilentPatch, and ModLoader are also installed, without confirmed versions or active states. No traffic mods, Proper Shaders, SkyGfx, VehFuncs, ImVehFt, or large vehicle packs are reported. This inventory does not establish that any listed mod causes the symptom; keep all of them and their settings unchanged during the first test.

The owner has two original images, `Captura de pantalla (62).webp` (04:54) and `(63).webp` (05:15), with the vehicles marked in blue, and reports they were visually reviewed previously. The image files are not included in this repository or available for independent inspection here. No in-game A/B has been run, and no cause is attributed to Vanilla Core Plus or another mod.

## Verified Project2DFX behavior

- `settings/SALodLights.json` defines the actual setting ID `LIGHTS.DistantTraffic`, default `2`: `0` Off, `1` Lights, `2` Vehicles. The matching English labels are in `settings/SALodLights.en.json`.
- `source/ComVars.ixx` clamps this value to 0–2 and documents `0` off, `1` lights only, `2` vehicles and boats. Its settings integration stores a plugin `.cfg` next to the ASI; it is not safe to assume a legacy `.ini` filename. If the installed module is named `SALodLights.asi`, inspect the adjacent `SALodLights.cfg` or use the plugin's ASI Settings UI.
- With the setting above zero, `source/SALodLights/dllmain.cpp` calls `UpdateDistantCarImpostors` and `RenderDistantCarImpostors`. `source/SALodLights/DistantCars.ixx` builds a separate `DistantTraffic::Simulation` from loaded vehicle path nodes and lane links, then renders those distant impostors. They are not evidence that native, nearby GTA traffic was extended or changed.
- The distant render code gathers the real vehicle pool and multiplies each impostor's fade by `realCars.Fade(...)`; it also fades by distance and camera FOV. This is a deliberate handoff near actual cars, not a global transparency setting.
- The same settings schema separates `DISTANCE.ViewDistance` (extra far clip/fog reach), `DISTANCE.DrawDistance` (objects and LODs), and `DISTANCE.DetailDistance` (small objects/vegetation). `ReadSettings` caps these when Open Limit Adjuster is absent. Rain and fog also reduce the distant simulation's density. These variables must not be changed during the first traffic A/B test.
- The distant-traffic simulation reduces its density by 35% when the in-game hour is 5 or earlier; fog can reduce density further. This changes how many distant proxies are simulated, not the separate distance/FOV/real-car fade applied to their rendered appearance. It is a relevant source behavior for the reported times, not proof of the symptom's cause.

Pinned source references:

- [Setting schema](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX/blob/0d16c6bb155f4a5fee55f9e82d03c9f343db2324/settings/SALodLights.json)
- [Setting application and Open Limit Adjuster caps](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX/blob/0d16c6bb155f4a5fee55f9e82d03c9f343db2324/source/ComVars.ixx)
- [Update/render hooks](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX/blob/0d16c6bb155f4a5fee55f9e82d03c9f343db2324/source/SALodLights/dllmain.cpp)
- [Path-based distant simulation, real-car fade, and impostor rendering](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX/blob/0d16c6bb155f4a5fee55f9e82d03c9f343db2324/source/SALodLights/DistantCars.ixx)

## Reversible visual A/B protocol

Do not install or remove mods. The owner-reported baseline is `LIGHTS.DistantTraffic=2`; confirm it in the installed `.cfg` before testing. Keep all other files, settings, and mods unchanged.

1. Treat the two original screenshots as condition A only if they were captured with the reported current value `2`. Otherwise, first capture A with the current configuration. Use the same save, two locations, third-person BMX view, camera direction, and FOV for both conditions. Record actual in-game time, weather/fog, resolution, frame-rate cap, and Project2DFX version; try to match 04:54 and 05:15. Capture three repeats per scene if practical.
2. Back up `SALodLights.cfg`. For condition B, change only `LIGHTS.DistantTraffic` from `2` to `1` (Lights); keep `DistantLights=1`, `DistantLightShadows=1`, all distance values, and every other mod/configuration unchanged. Apply the change as supported by the installed version, then recapture the same scenes. This removes Project2DFX's distant vehicle models while keeping its distant-light mode enabled.
3. Restore the exact original `.cfg` after B and verify `LIGHTS.DistantTraffic=2`. If time, weather, camera, or location differs materially, record the difference rather than treating the pair as fully matched.
4. Compare vehicle silhouettes and motion separately from head/tail lights, and note pop-in, fade near real vehicles, and repeatability. If the faint vehicle bodies disappear at `1` while lights remain, that supports Project2DFX distant impostors contributing in that scene; if they remain, it weakens that explanation but does not identify an alternative. Do not infer native traffic behavior from distant impostors alone.

If vehicles disappear at `1` while lights remain, the result is consistent with Project2DFX distant vehicle impostors contributing in that scene; it is not proof of a broader incompatibility. If the symptom remains, this source path is not supported as its explanation; inspect the recorded active graphics/LOD/streaming mods, native LOD/streaming, and weather/fog without changing multiple variables at once.

## Blockers and next step

Project2DFX presence, the reported current setting, other installed mods, scene, and two capture times are now owner-reported. The exact plugin version, original image files, controlled repeatability, and A/B results remain unavailable; the owner has not changed any settings and no in-game test has been run. Read-only runtime instrumentation remains deferred: BOOT-001 has no approved GTA fingerprint, and this work adds no hooks or memory reads. See [PERF-001](https://github.com/castrorios98/vanilla-core-plus/issues/4) for the separate performance baseline; no performance claim is made here.
