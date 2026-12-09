# FIELD-INTEROP-040 — provider conflict resolution (synthetic host)

Branch: `freebuff/field-interop-040`  
Commit: `f58a99e9b79fbbbd29b02f78665286004ca4b2fd`  
Issue: #40 (critical)  
Status: host validation only. No GTA execution, no native hook, no merge to `main`.

## Cause

The cooperative gateway treated any second mounted provider as a global ambiguity.
`discoverProject` therefore failed for a foreign provider even when that provider's
project and capabilities matched the request. This let one provider (Vehicle
Physics in the reported session) block Car Owner and Gas Station discovery.

## Change

`tests/compat_abi/gateway.cpp`:

- `discoverProject` now selects a provider by project among mounted providers.
  It returns `ABSENT` with no providers, `UNSUPPORTED` when no provider matches
  the project, `AMBIGUOUS` when more than one matches, and the provider view when
  exactly one matches. Global `discover` still requires exactly one provider.
- `mount` keeps monotonic generation safety and rejects stale/duplicate
  generations, so a provider cannot overwrite or reuse a foreign provider's
  generation.
- `subscribe` and `publish` still require exactly one active provider. This keeps
  the cooperative handoff safe: discovery can see independent providers, but only
  the sole owner drives the shared tick.

## Validation

Windows x86, Visual Studio 2022 BuildTools, Release:

- `cmake -S . -B build -A Win32 -DBUILD_TESTING=ON -DVCP_BUILD_ASI=ON`
- `cmake --build build --config Release` -> 0
- `ctest --test-dir build -C Release` -> 36/36 passed

Targeted checks: gateway, fault recovery, hook ownership, traffic passive,
core026 identity.

## Limitations

- Validation is synthetic host only. No GTA process, no ASI load in game, no
  native hook and no real Vehicle Physics / Gas Station / Car Owner binaries.
- `subscribe` and `publish` still need sole ownership. Coexistence is currently
  discovery and registration visibility, not simultaneous tick driving.
- Fuel-zero and mission-protection behavior belong to Car Owner / Gas Station
  and were not changed in this repository.

## Pending

- Native provider discovery and lifecycle adapter for the three mods.
- Per-mod adoption of `discoverProject` by project ID instead of global discovery.
- Field evidence: original Dec 8 logs, load-order matrix and revocation tests in
  the real mod set.
- Independent review before any hook or ASI activation.