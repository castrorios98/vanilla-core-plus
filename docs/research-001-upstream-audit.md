# RESEARCH-001: upstream feature and ownership audit

**Captured:** 2026-12-01
**Target:** Grand Theft Auto: San Andreas 1.0 US, Windows x86
**Purpose:** Inform an independent, modular Vanilla Plus implementation. This is a source and compatibility audit, not permission to copy code or redistribute game assets.

## Executive findings

- Several upstream projects modify overlapping engine areas. Combining them by enabling every feature would create patch ownership conflicts, not an automatic performance improvement.
- SilentPatch is the established fixes baseline. MixSets documents numerous duplicate fixes and tunables; its own description identifies a wheel-fix conflict with SilentPatch and ships that option disabled by default.
- Project2DFX is a rendering/visibility feature set, including optional distant-traffic proxies. It can change the appearance, workload, and LOD/fade behavior relevant to VIS-001; it is not evidence that faint distant vehicles are a vanilla bug.
- OLA and fastman92 Limit Adjuster (FLA) are distinct projects. OLA has a permissive MIT license and a conservative “leave limits changed by another mod alone” behavior. FLA’s repository says its source is for viewing only; no source is imported.
- Proper Streaming is currently described by its publisher as using a 64-bit external texture bridge, multithreading, texture deduplication/compression/mipmap streaming, preload, and automatic unloading. No public source or reuse license was located. Its external process also conflicts with Vanilla Core Plus’s one-ASI/no-helper-process constraint.
- Plugin-SDK has a permissive, attribution-preserving license, but is a large API/address wrapper dependency rather than a required runtime. It is not included in this foundation.
- GTA Reversed is a full reverse-and-replace project, not a feature plug-in. Its current README requires a 5,189,632-byte “Compact exe” and explicitly says this is not the 1.0 US executable. It also has no license file at the inspected repository root. Its code and binary assumptions are not reused.
- **No gameplay patches, code from these projects, third-party binaries, or game assets are included.** Exact target-specific expected bytes for future Vanilla Core Plus patches remain unverified; the first project build should therefore remain inert.

## Source revisions and licensing

All GitHub links below are pinned to the inspected commit, rather than a floating branch, unless the source is explicitly a web article.

| Project | Source revision / source | License status at inspected revision | Reuse decision |
|---|---|---|---|
| Project2DFX | [ThirteenAG/III.VC.SA.IV.Project2DFX @ `0d16c6b`](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX/tree/0d16c6bb155f4a5fee55f9e82d03c9f343db2324) | GPL-3.0 license file | No code import. A combined derivative may carry copyleft obligations; obtain legal review and decide project licensing before considering it. |
| Open Limit Adjuster (OLA) | [GTAmodding/III.VC.SA.LimitAdjuster @ `cc429fe`](https://github.com/GTAmodding/III.VC.SA.LimitAdjuster/tree/cc429fe5b5738a3629fb766132db7c71add10e31) | MIT | Technically reusable with required copyright/license notice, but no code copied. Prefer compatibility via documented exports and ownership checks. |
| fastman92 Limit Adjuster (FLA) | [fastman92/fastman92_limit_adjuster @ `646abb1`](https://github.com/fastman92/fastman92_limit_adjuster/tree/646abb109014714ea6e64bf8e3f1d2bf9b63a3fd) | No open-source license file found at root; README says “source code here is only for viewing purposes.” | Do not copy, adapt, or redistribute. Use only public factual documentation; ask the author for permission for any other use. |
| Proper Streaming | [Publisher article, v1.3](https://www.mixmods.com.br/2026/12/proper-streaming/) | No public source repository or code license located; article links to a binary download | No binary inspection, bundling, or code reuse. Treat feature descriptions and performance figures as publisher-reported, not independently verified. |
| Framerate Vigilante | [GTAmodding/FramerateVigilante @ `5f8191f`](https://github.com/GTAmodding/FramerateVigilante/tree/5f8191f7308e1d7623768b396f867a8a2cccf27d) | MIT | Reuse is legally possible with notice, but code is not copied. Use as a research reference only. |
| MixSets | [JuniorDjjr/SA-MixSets @ `3c6edec`](https://github.com/JuniorDjjr/SA-MixSets/tree/3c6edecb343819357ad9b4c45658fbaaa9ec7d90) | MIT | Reuse is legally possible with notice, but code is not copied. Its fixes/options are used as a duplicate-ownership checklist. |
| SilentPatch | [CookiePLMonster/SilentPatch @ `7497654`](https://github.com/CookiePLMonster/SilentPatch/tree/74976544adc196fa664831ddc59778e684cf6af0) | MIT | Reuse is legally possible with notice, but code is not copied. Treat installed SilentPatch behavior as a compatibility baseline and avoid duplicating its fixes. |
| Plugin-SDK | [DK22Pac/plugin-sdk @ `15f15b6`](https://github.com/DK22Pac/plugin-sdk/tree/15f15b60bbf74c106e1b496ff92c98764abf4605) | Permissive license with attribution, alteration-marking, and notice-retention conditions (custom/zlib-style, not assumed to be SPDX zlib) | Do not vendor for the foundation. If future code uses it, pin revision, include the exact license notice, identify modified files, and audit transitive dependencies. |
| GTA Reversed | [gta-reversed/gta-reversed @ `7beed6d`](https://github.com/gta-reversed/gta-reversed/tree/7beed6d04dc4a113dcce06e096c1d432882896de) | No license file found at inspected root | No code reuse or adaptation absent an explicit license. Its target executable also differs from this project’s target. |

## Technical findings by project

### Project2DFX

The pinned README describes city-scale distant lamp/streetlight coronas, adjustable draw/view/detail/shadow distances, and optional 3D distant cars with directional lights. The source tree has explicit `SALodLights`, `DistantTraffic`, `DistantCarRenderer`, and distant-car mesh components. This is a material overlap with future Vanilla Plus visibility, LOD, lighting, and draw-distance modules.

For VIS-001, distant traffic proxies, ordinary vehicle LOD/fade, fog/weather far-clip, and streaming must be separated in matched tests. Disabling Project2DFX by itself is a diagnostic control, not a fix. Raising view or draw distance may increase CPU/GPU work and change the fog/LOD transition; it is not justified for the initial 30-FPS target without measurements. GPL-3.0 is a separate licensing concern from technical compatibility.

### Open Limit Adjuster (OLA)

OLA’s pinned README documents on-demand growth for many pools and engine lists, including LOD render lists, alpha lists, stored shadows, point/bright lights, particles, model stores, handling, collisions, and streaming. It supports GTA SA 1.0 US (Hoodlum and compact executables), leaves unsupported versions alone, and exports `OpenLA_GetVersion`, `OpenLA_GetLimit`, and `OpenLA_GetStreamingBudget`. Its v2 changelog says limits already changed by another mod are left to that mod; the README also warns OLA must load before Mod Loader patches the game.

These are useful interoperability patterns, not a reason to expand limits automatically. Pool growth can increase memory use and alter fixed-array assumptions in other plugins; OLA itself documents compatibility exceptions for older SkyGfx and Proper Shaders. Avoid replacing or duplicating OLA’s adjustments. If the combined product eventually owns a specific limit, first query documented exports and record the pre-existing capacity and memory cost.

One concrete reference in the OLA README is the explosion-array operand at `0x736AD1` (`add esi, aExplosions`) for plugins that directly access that array. This is not a Vanilla Core Plus patch address or a portable signature: the README does not supply expected bytes, and the target executable’s exact fingerprint has not been validated here. Do not copy this address into an active patch table.

### fastman92 Limit Adjuster (FLA)

FLA is not OLA. Its README describes extension of limits including complex ID, weapon, handling, car-group, and map limits; the repository describes modification/recompilation of executable code at scale. Its repository has substantial source material but labels it “only for viewing purposes”; there is no permissive reuse grant. FLA’s broad limit and streaming ownership overlaps with OLA and future Vanilla Plus capacity modules. Do not rely on simultaneous activation without a per-limit compatibility test, and do not copy source.

### Proper Streaming

The publisher’s v1.3 article describes a separate 64-bit texture bridge to hold textures outside the 32-bit process, texture hashing/deduplication, multithreaded compression, mipmap streaming, preload, and unloading of stale assets. It reports RAM reductions (including a 3 GB to 600 MB test and roughly 40% compression saving), but those are not independent benchmarks and do not establish frame-time improvement. The article says the streaming memory limit remains 2,048 MB, recommends OLA or well-configured FLA, and calls out compatibility/install conflicts with Improved Streaming and Load Whole Map.

This design introduces a second executable/process and cross-process texture/asset state, so it is incompatible with the current one-ASI requirement and materially raises failure, compatibility, security, and support scope. No public source code or license was found. Do not port its claims or binary into Vanilla Plus. For the project’s HDD/30-FPS target, first record streaming stalls and working-set/page-fault data under repeatable routes before implementing a smaller in-process change.

### Framerate Vigilante

The repository is MIT-licensed and requires Plugin-SDK. Its source is focused on reverse-engineered fixes to frame-rate-dependent game behavior; it is not a generic frame limiter or evidence that uncapping makes the game safe. The inspected source defines a 50/30 normalizer and makes timing-sensitive corrections. Such code overlaps directly with frame pacing and can change gameplay/physics timing. Preserve the 30-FPS baseline, avoid global timer rewrites, and validate each proposed correction in a controlled build and mission/save regression suite.

### MixSets

The inspected v4.3.7 source is an ASI with a large INI-driven catalog (the accompanying article calls out 285 settings), spanning FPS selection, streaming memory, CPU priority, fixes, vehicle/ped density and spawn distances, LOD/vehicle visibility, and rendering/effects. It is a useful candidate-feature and conflict inventory, not a safe default profile. Its own feature description says the vehicle-wheel fix conflicts with SilentPatch and is disabled by default; it also lists fixes already in SilentPatch, including mouse behavior and removal of the 14-ms delay.

Centralized configuration in Vanilla Core Plus should not imitate the scale of MixSets without a measured test for each option. Treat overlapping fix names as possible duplicate ownership even when their labels differ; compare actual code sites and observed behavior before enabling either implementation. The inspected Git commit dates to 2022, so newer downloadable builds or feature descriptions must be re-pinned and re-audited before any decision.

### SilentPatch

The MIT-licensed project is the established vanilla-preserving bug-fix baseline, covering critical crashes/blockers and many compatibility or correctness fixes. Its pinned San Andreas changelog distinguishes fixes that work on 1.0/Steam/RGL from those requiring 1.0 and marks INI-configurable behavior. It documents removal of the 14-ms frame delay; MixSets separately identifies overlapping timing and other fixes.

Compatibility policy: retain SilentPatch; do not silently disable, replace, or reapply its fixes. Maintain a feature-to-site ownership matrix, test with the supported SilentPatch version enabled, and require an explicit compatibility justification before a duplicate fix is introduced. SilentPatch’s use of executable-specific code and multi-version support is a model for per-build validation, not a binary patch list to copy.

### Plugin-SDK

Plugin-SDK is a multi-game plugin development kit containing game wrappers, hooks/injector utilities, and address-based APIs. Its license permits reuse subject to preserving notices, marking altered versions, and not misrepresenting authorship. It is a build-time convenience, not a requirement for an ASI.

Depending on the full SDK would enlarge the dependency and make its game-version assumptions part of this project’s compatibility surface. Prefer a small internal boundary and no vendored SDK. If a later feature genuinely needs it, pin the exact revision and audit included modules, hooks, and each dependency’s license separately.

### GTA Reversed

GTA Reversed documents and replaces large portions of San Andreas code, with an extensive function-hooking/build system. Its README states that its required 5,189,632-byte Compact executable is **not** the 1.0 US executable. The inspected `dllmain.cpp` performs substantial work during `DLL_PROCESS_ATTACH` (including checking a hard-coded RenderWare pointer, loading symbols/configuration, creating managers, and injecting hooks). That is not a safe loader-lock initialization pattern for this project and must not be copied.

The repository is valuable as a research source only after each function is reconciled with the exact target build. Its target mismatch and lack of an inspected license file independently rule out transplanting code or hook assumptions.

## Hook addresses, expected bytes, and executable identity

This audit records source revisions and publicly documented ownership, but it does **not** claim a complete table of binary patch sites. Most README/changelog feature names do not identify their precise instruction sites or expected pre-patch bytes; where source implementations support multiple executable variants, a raw address alone is unsafe. The OLA `0x736AD1` example above is a documented operand reference only, with no expected-byte sequence.

Before any gameplay hook is added, each Vanilla Core Plus patch must have a reviewed manifest entry containing:

1. Exact GTA SA 1.0 US executable SHA-256 and PE identity, captured from a clean, legally obtained executable.
2. Module/feature owner, source/research rationale, address or uniquely resolving signature, expected bytes and length, and affected instruction/function.
3. Before/after disassembly, range/relocation review, initialization-thread proof, duplicate-owner check, rollback behavior, and regression test evidence.

No clean game executable was available in this task workspace, so the build allowlist and patch-site byte signatures have deliberately not been guessed. Unsupported/unknown identity must remain inert. The first release is not to claim that it recognizes or patches the game until the exact manifest has been independently checked.

## Architecture and compatibility recommendations

- One small x86 ASI with a loader-lock-minimal `DllMain`; do not start a worker, open files, initialize logging, or call game APIs from `DllMain`. No game hooks are installed by the foundation.
- Shared core services: bounded INI parser, bounded diagnostics/log buffer, executable identity policy, module state (`disabled` / `diagnostic` / `active`), and a patch ownership registry. No per-feature INI files.
- The default is no gameplay change: all future features disabled until a specific module is justified; diagnostics may be enabled explicitly.
- Before applying a patch: prove target identity, compare all expected bytes, reserve the patch site for one owner, and fail closed on mismatch or collision. Do not use wildcard byte patterns without a documented uniqueness check.
- Start with telemetry and a repeatable reference setup, not broader draw distance, automatic pool growth, a timer rewrite, or an external streaming bridge.
- Keep compatibility tests for clean 1.0 US, SilentPatch, OLA, Project2DFX, Mod Loader, and the existing Vanilla Plus stack, tested one-at-a-time and in the supported combination.

## Performance and VIS validation

The 30-FPS goal is a test target, not a performance claim. The 33.33-ms frame budget should be measured using the PERF-001 matched setup and route. Record median/p95/p99 frame times, frames over budget, stalls (at least separate `>50 ms` and `>100 ms` buckets), working set/commit, available streaming counters, and diagnostics-on/off overhead. Repeat cold and warm runs with identical settings and baseline mod inventory. Include missions, interiors, fast travel, and save/load.

For VIS-001, compare clean vanilla, the current mod stack, and Project2DFX enabled/disabled individually at the same viewpoint, time/weather, and camera. Record distance, model/LOD, observed alpha/transparency, and timing. Separate LOD/fade, render alpha/state, fog/far-clip, Project2DFX proxies, and streaming. Do not patch vehicle rendering based on a single night-time observation.

## Open questions / next evidence

- Obtain and independently fingerprint the clean GTA SA 1.0 US executable; capture PE metadata and SHA-256 in a reviewed build manifest.
- Inspect the exact-version source sites and expected bytes for each candidate patch, then have the second reviewer validate the disassembly and ownership map.
- Ask for permission/license terms before considering any source that is view-only, unlicensed, or unavailable; preserve required notices for any MIT/permissively licensed code considered later.
- Establish and publish the PERF-001 baseline on the reference Ryzen 5 5600/RX 550/HDD machine; do not extrapolate upstream performance claims.
- Re-test current releases and license states immediately before any reuse decision; this report pins source snapshots, not future upstream changes.
