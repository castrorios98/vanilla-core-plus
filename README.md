# Vanilla Core Plus

Performance, stability and engine enhancements for GTA San Andreas 1.0 US (Windows x86).

## Mission
Preserve original visual identity and gameplay through a lightweight, modular, configurable foundation for Vanilla Plus. Independent project, not a redistribution of existing mods.

## Roadmap
1. Core and diagnostics: executable validation, configuration, patch ownership, frame times, memory and streaming counters.
2. Vehicle visibility: investigate distant transparent or poorly defined vehicles before applying fixes.
3. Render distance: independent entity categories, LOD and atmospheric consistency.
4. Streaming: measured memory budgets and reduced stalls.
5. Limits: validated, individually configurable engine capacity changes.
6. Framerate: precise pacing and verified timing fixes.
7. Lighting: distant lights and configurable effects.
8. Integration and regression testing.

## Engineering rules
- One ASI with independently controlled modules; no external background process.
- Fail closed on unsupported executable signatures or conflicting patches.
- No original game file modifications or mandatory heavy shaders.
- Preserve SilentPatch compatibility and avoid duplicate fixes.
- No third-party code imports before revision-specific license and attribution review.
- Do not remove existing mods until replacement behavior is validated.
- Measure performance and validate missions, saves, interiors and transitions before release.
- No automatic limit expansion or runtime structural memory changes without evidence of safety.

## Reference target
GTA SA 1.0 US, Windows x86, 1920x1080 at 30 FPS, modest GPU and HDD storage. Performance claims require measured evidence.

## Status
The C++17 foundation is in place; the Windows x86 build has not been compiled on this host (no MSVC or 32-bit toolchain), so CI status for that target is unverified. The ASI entry point is intentionally inert: it performs no game initialization, reads no process memory, and installs no hooks or patches. Core utilities have portable unit tests. No executable fingerprint has been approved, so no game build is currently admitted; compatibility and performance claims remain unvalidated.

## Build and tests

```powershell
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

For the Windows x86 ASI, use a Visual Studio developer environment:

```powershell
cmake -S . -B build -A Win32 -DBUILD_TESTING=ON -DVCP_BUILD_ASI=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

See [CORE-001 implementation notes](docs/core-001.md) for safety limits and rollback. See the [upstream audit](docs/research-001-upstream-audit.md) for pinned revisions, licenses, and compatibility findings.

See [CORE-002 implementation notes](docs/core-002.md) for range-based patch ownership and the versioned INI schema.

### Portable candidates (not active)

These candidates compile into `vcp_core` and pass their suites, but **none is hooked, loaded into GTA or validated in-game**:

- [FPS-001](docs/FPS-001-FRAMERATE-CORRECTION.md) — frame-rate-correct vehicle deceleration (linear and exponential), tested at 30/40/60 FPS.
- [FIX-001](docs/FIX-001-SILENTPATCH-TIMER.md) — game clock that does not freeze above 1000 FPS.
- [MEM-001](docs/MEM-001-STREAMING-BUDGET.md) — validated streaming memory budget.
- [LIMIT-001](docs/LIMIT-001-CAPACITY-LIMIT.md) — reversible capacity-expansion mechanism.
- [RENDER-001](docs/RENDER-001-DISTANT-LIGHTS.md) — distant-light visibility, fade and LOD selector.
- [RENDER-002](docs/RENDER-002-RENDERWARE-STATE.md) — alpha-test state scope with exact RenderWare restore.
- [STREAM-001](docs/STREAM-001-STREAMING-SCHEDULER.md) — bounded streaming preload queue, per-frame caps and pressure eviction.
- [NATIVE-001](docs/NATIVE-001-NATIVE-BINDING.md) — admission, byte verification, ownership and rollback contract for one native site.
- [VIGIL-001](docs/VIGIL-001-PRECISE-FRAME-PACING.md) — precise 30 Hz pacing with learned wait overshoot.
- [AIM-001](docs/AIM-001-VERTICAL-SENSITIVITY.md) — aspect-aware vertical mouse sensitivity.
- [CORE-028](docs/INTEGRATION-CORE-028.md) — INI settings and gated adapters for the four modules above.
- [CORE-029](docs/INTEGRATION-CORE-029.md) — streaming, native binding and the two new corrections, with the conflict review.
- [CORE-047](docs/FREEBUFF-CORE-047.md) — passive automatic diagnostics: frametime, streaming, memory, limits, I/O, lights and content, with automatic incident capture and no manual marker or key.
- [CORE-048](docs/FREEBUFF-CORE-048.md) — first native pilot: bounded log file with rotation, incident reuse, verified source contract and INI configuration. Portable only: no hook, no GTA, no install.
- [CORE-049](docs/FREEBUFF-CORE-049.md) — passive GTA diagnostics adapter: accreditation gate, caller-supplied frames, verified streaming view, isolated stutter detection, INI opt-in. Portable only: no hook, no game memory read, no install.

No executable fingerprint is approved, no adapter installs a hook, and no candidate is called from `asi_entry.cpp`.
