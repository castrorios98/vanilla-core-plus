# CORE-019/020/021 — Independent evidence audit (2026-12-05)

**Status:** RESEARCH + HOST-ONLY REVIEW; NOT native admission or permission to patch GTA. Received DeepSeek CORE-019 and Perplexity CORE-020 as owner-pasted reports. This document reconciles them with verified public source at pinned revisions and a local compiler check.

## Verified source references

- gta-reversed commit `e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1`: [Pool.h lines 29-32](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Core/Pool.h#L29-L32) defines a **7-bit** `Ref` and 1-bit `IsEmpty` (not eight bits of generation). [New() lines 212-217](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Core/Pool.h#L212-L217) increments Ref on normal allocation. [GetRef/GetAtRef lines 277-290](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Core/Pool.h#L277-L290) encodes index and full state byte; checks bounds and state equality. [CreateAtRef lines 231-240](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Core/Pool.h#L231-L240) directly sets Ref from a supplied handle; consequently **not all allocation paths are guaranteed to be monotonic**.
- gta-reversed same commit: [TaskManager.h lines 48-51](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Tasks/TaskManager.h#L48-L51) contains task pointers and ped pointer, not an authority token; [lines 171-179](https://github.com/gta-reversed/gta-reversed/blob/e80afe41b7fed5c2f9f8bb2d87e0cc2466d5e1c1/source/game_sa/Tasks/TaskManager.h#L171-L179) expose task replacement. Neither proves ownership/exclusivity.
- Plugin-SDK pinned commit `15f15b60bbf74c106e1b496ff92c98764abf4605`: [CVehicle.h lines 226-231](https://github.com/DK22Pac/plugin-sdk/blob/15f15b60bbf74c106e1b496ff92c98764abf4605/plugin_sa/game_sa/CVehicle.h#L226-L231) includes `CPed* m_pDriver`; [CPool.h lines 173-181](https://github.com/DK22Pac/plugin-sdk/blob/15f15b60bbf74c106e1b496ff92c98764abf4605/plugin_sa/game_sa/CPool.h#L173-L181) contains handle encode and bounds/state verification. These are reverse-engineered source artifacts, **not proof of exact runtime offsets, verified hook sites, threads, or trust/authority ownership on the installed GTA SA 1.0 US binary**.

## Critical correction: identity is not permanent

The original `Ref` field is only 7 bits. A sufficiently reused slot can eventually repeat its generation (roughly a 128-cycle period for the ordinary increment path), and `CreateAtRef` may directly select the value. Therefore `slot+Ref` is insufficient as a durable globally unique identity. The consumer must additionally have an independently trustworthy epoch/lifetime or a validated, non-wrapping provider generation plus loss/restart invalidation. Native availability of such a provider **remains unproven**.

## DeepSeek CORE-019: independently checked

- Extracted the user-provided C++17 mock and ran `g++ -std=c++17 -Wall -Wextra -pedantic -fsyntax-only`. **As submitted, compilation fails**: `std::unordered_map<uint64_t,bool>::insert(token_id)` does not accept a scalar key.
- For diagnostic purposes only, changed that local line to `producers_.insert({token_id,true})`, compiled on local Linux g++ and ran the mock. **15/15 demo assertions passed**, but this is NOT an original-code pass, Win32 x86 build, native producer proof, or integration test.
- Its authority registry uses **only the slot number** as key. Ped and vehicle pools can have the same slot, different epochs can share slot, and recycled slots can inherit stale grants.
- `validator_epoch()` returns constant `1`; epoch restart is not meaningfully tested.
- `unregister_producer()` leaves existing entries in `authorities_`; the disconnect test merely tries `grant()` again and never checks that old authority was revoked. **Independent local runtime diagnostic** (with the one-line compile-only repair) prints `DIAGNOSTIC_AUTHORITY_AFTER_DISCONNECT=1`, while the mock still reports every test passed. This confirms stale authority survives producer disconnection in the mock.
- The purported wrap test runs only 255 allocations using **8-bit** simulation, whereas engine Ref is 7-bit, and it checks a fabricated `generation=0` rather than proving a previously issued handle never becomes valid again after rollover.
- Tests 9/10 use isolated sequence/batch predicates disconnected from the manager's actual `grant()` decision. `assert` may be compiled out with `NDEBUG`, so unconditional output that tests passed is misleading.
- The priority order MISSION > SCRIPT > POLICE > TRAFFIC and POLICE overriding TRAFFIC are **hypothetical policy**, not demonstrated native exclusive ownership, and directly granting Mission tokens in a mock must not be mistaken for knowledge of real mission control.
- Driver comparison uses raw `void*` and requires a caller-supplied pointer; no safe producer or lifetime proof exists. Treat no driver observation as **unknown**, not `nullptr`-certified.

## Integration gate (fail closed)

1. Preserve native mod behavior and ABI v1.1; OFF/inert by default. No new hooks, scripted tasks or Wanted writes.
2. Verify actual producer and snapshot provenance; include pool type, slot, trusted lifetime/generation, epoch, sequence and batch integrity, driver generation, mission/script veto and exclusive authority owner. Any unproven field: UNKNOWN and no admission.
3. Identity validation MUST be coupled to the authoritative producer's lifetime; never assume 7-bit engine Ref has no ABA.
4. Grant key must include resource type/identity and epoch, not bare slot. Revocations must be effective and testable on disconnect, restart, stale sequence, overflow and driver swap. Avoid assumed priorities.
5. Supply host-only negative tests directly exercising admission on every failure and assertions operative in Release. Then independent Win32 x86 Debug/Release and exact artifact verification; GTA remains untouched until owner explicitly approves the pre-GTA gate.

## Pending

- Kilo issue #19: inspect implementable native producer and deliver fail-closed contract/tests, not synthetic authority.
- Core issue #15/#16: find real source of exclusive environmental task ownership and native restart/driver events. Do not turn these reports into permission to activate Police.
- Upstream research gaps: exact mission ownership/flags, lifetime/epoch, loader order, runtime address verification, synchronization and proof of producer arbitration.

**No merge to main, no GTA execution/installation, no Actions or Codex in this checkpoint.**
