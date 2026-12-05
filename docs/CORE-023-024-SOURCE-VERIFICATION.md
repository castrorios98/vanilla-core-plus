# CORE-023/024 — Independent source verification (2026-12-05)

**Scope:** Perplexity CORE-023 (mission/lifecycle) and Copilot CORE-024 (ABI), checked directly against pinned repository sources. This is evidence review, not native approval. Owner supplied both external reports; no additional external-agent tasks were commissioned.

## Verified at exact pinned upstream revision

gta-reversed revision `e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1`:

| Evidence | Verified permalink | Interpretation and limits |
|---|---|---|
| Vehicle origin enum: RANDOM=1, MISSION=2, PARKED=3, PERMANENT=4 | [Vehicle.h L80-L85](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Entity/Vehicle/Vehicle.h#L80-L85) | Positive mission origin, not proof that a random vehicle is script-free |
| Vehicle origin field and IsMissionVehicle() | [Vehicle.h L368-L370](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Entity/Vehicle/Vehicle.h#L368-L370), [L750-L752](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Entity/Vehicle/Vehicle.h#L750-L752) | IsMissionVehicle() tests `m_nCreatedBy == MISSION_VEHICLE` |
| SetVehicleCreatedBy changes origin and updates car counters before/after | [Vehicle.cpp L3074-L3081](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Entity/Vehicle/Vehicle.cpp#L3074-L3081) | A positive mission flag can change; recheck at each permitted use |
| Ped origin enum: PED_UNKNOWN, PED_GAME, PED_MISSION, PED_GAME_MISSION | [Ped.h L80-L85](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Entity/Ped/Ped.h#L80-L85) | Ped mission signal exists, contrary to previous lack of evidence |
| Ped origin helpers: IsCreatedByMission() tests PED_MISSION | [Ped.h L545-L548](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Entity/Ped/Ped.h#L545-L548) | Does not prove other values are mission-free; PED_GAME_MISSION is distinct |
| Script cleanup helper adds entity if script uses cleanup | [CharacterCommands.cpp L40-L45](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Scripts/Commands/CharacterCommands.cpp#L40-L45) | Positive cleanup association is a veto candidate, absence cannot authorize modification |
| TheScripts::MissionCleanUp static reference | [TheScripts.h L464-L466](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Scripts/TheScripts.h#L464-L466) | Code declaration/reference, not verified address in target EXE |
| CleanUpThisPed checks mission creation and can reset origin | [TheScripts.cpp L566-L578](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Scripts/TheScripts.cpp#L566-L578) | Script cleanup is state-changing; inspect full function before using as lifecycle contract |
| CleanUpThisVehicle checks mission origin and changes it to RANDOM | [TheScripts.cpp L666-L678](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Scripts/TheScripts.cpp#L666-L678) | Explicit mission-to-random transition; random afterward still does not prove exclusive task permission |
| CPools::Initialise constructs ped/vehicle pools | [Pools.cpp L68-L78](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Pools.cpp#L68-L78) | Demonstrates pool initialization, not restart coverage |
| CPools::ShutDown deletes pool instances | [Pools.cpp L92-L110](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Pools.cpp#L92-L110) | Demonstrates cleanup implementation, not runtime ordering for every load/restart |
| CGame shutdown removes player's ped and tears down subsystems | [Game.cpp L234-L253](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Game.cpp#L234-L253) | Illustrates lifecycle, but no proof all restart routes emit Core epochs |

Plugin-SDK fixed revision `15f15b60bbf74c106e1b496ff92c98764abf4605`:

- [CVehicle.h L228-L231](https://github.com/DK22Pac/plugin-sdk/blob/15f15b60bbf74c106e1b496ff92c98764abf4605/plugin_sa/game_sa/CVehicle.h#L228-L231) declares `CPed* m_pDriver`.
- [CPool.h L173-L181](https://github.com/DK22Pac/plugin-sdk/blob/15f15b60bbf74c106e1b496ff92c98764abf4605/plugin_sa/game_sa/CPool.h#L173-L181) exposes handle construction/resolution.
- Neither grants thread safety, pool lifetime guarantees, authority over tasks, or verified runtime offsets.

## CORE ABI inspected directly at exact candidate

Candidate `b809f5b19a652fa37b7c2f7f5f0e2dd6d63f3131`:

- [compat_abi.h L7-L15](https://github.com/castrorios98/vanilla-core-plus/blob/b809f5b19a652fa37b7c2f7f5f0e2dd6d63f3131/include/vcp/compat_abi.h#L7-L15): Win32 x86-only and `__cdecl`; public ABI major 1, minor 0 plus additive project identity minor 1.
- [L39-L51](https://github.com/castrorios98/vanilla-core-plus/blob/b809f5b19a652fa37b7c2f7f5f0e2dd6d63f3131/include/vcp/compat_abi.h#L39-L51): cooperative project IDs **identify but do not authenticate** consumers.
- [L76-L96](https://github.com/castrorios98/vanilla-core-plus/blob/b809f5b19a652fa37b7c2f7f5f0e2dd6d63f3131/include/vcp/compat_abi.h#L76-L96): reserved token wrap values, synchronous borrowed event callbacks on owner thread, no gateway reentry/detach/unload from callback; module and userdata stay alive until confirmed unsubscribe. These are actual documented contracts; no claim they are enforced in every implementation path.
- [L98-L135](https://github.com/castrorios98/vanilla-core-plus/blob/b809f5b19a652fa37b7c2f7f5f0e2dd6d63f3131/include/vcp/compat_abi.h#L98-L135): callback/userdata registration, unsubscribe, query table and additive `discover_project` v1.1.
- [L150-L176](https://github.com/castrorios98/vanilla-core-plus/blob/b809f5b19a652fa37b7c2f7f5f0e2dd6d63f3131/include/vcp/compat_abi.h#L150-L176): explicit ABI structure sizes and offsets asserted for Win32 x86; the old table is 28 bytes and v1.1 extends it to 32 bytes. Existence of static assertions is verified, not their runtime compatibility with every DLL.
- [CORE-016.md L11-L21](https://github.com/castrorios98/vanilla-core-plus/blob/b809f5b19a652fa37b7c2f7f5f0e2dd6d63f3131/docs/CORE-016.md#L11-L21): Traffic/Core candidate declares synthetic fixture only and lists prior Win32 x86 host evidence (27/27 Debug and Release, 52 model checks, 134 binary checks) **as reported by that document**; not re-run in this review. Traffic owns only its own publication candidate. Restart ownership, native producers and exact installed loader chain remain unresolved.

## Reconciliation with Copilot hypotheses

H-01/H-02/H-03/H-05/H-06 are important **if consumers violate the explicit no-unload/unregister discipline or implementations fail to enforce it**. The header already specifies synchronous owner-thread callbacks, no reentry, and borrowed context lifetime; so these are not independently confirmed existing bugs. Need source-level implementation and targeted host tests before severity labels can be assigned to real code.

H-07/H-08/H-09/H-10: epoch/sequence wrap, incomplete batches, stale recovery should fail closed. ABI event contains `epoch` and `sequence`, but not an authenticated native ownership token or atomic batch completion. A generic recommendation to use modular wrap comparisons must not override actual fail-closed token exhaustion rules. No unverified protocol change.

H-11: structure sizes and offsets are statically asserted. ABI compatibility is not automatically disproven; confirm old/new binary interop with exact build artifacts.

## Concrete restrictions and next checks

- Mission-positive `IsMissionVehicle()`, `IsCreatedByMission()`, or cleanup membership may justify a **veto**. Their absence does NOT grant Traffic/Police authority.
- A positive flag must be checked again at permitted decision time, using a trustworthy current entity snapshot; no dereferencing stale pointers. An upstream code location does not prove installed GTA 1.0 US bytes/layout or ownership.
- Need line-verified source for actual provider implementation and native restart paths, exact binary profiles, callback detach/drain and producer arbitration. Until then keep authority UNKNOWN, native admission OFF, ABI unchanged.
- Preserve Kilo credit and ongoing CORE-KILO-018. Do not start or assign CORE-KILO-021.
- No GTA execution, new hooks, merge to main, Actions or Codex performed for this review.
