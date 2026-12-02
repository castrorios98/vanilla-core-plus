# INTEROP-003 — Source audit and staged integration strategy

## Evidence

Gas Station main d0611f7 [CMakeLists.txt](https://github.com/castrorios98/vanilla-gas-station/blob/d0611f72c63e12d17c1a6794efc2f3b5db822552/CMakeLists.txt) uses juicermv/plugin-sdk release 3aee1bf_20-10/msvc.zip, linked plugin.lib. Reviewed corresponding repository commit 3aee1bfbfac78252cd4e64da59a6a811a2b9ada1 (source tag prefix, not independently compared with release archive bytes or user's installed ASI).

- [Events.cpp line 74](https://github.com/juicermv/plugin-sdk/blob/3aee1bfbfac78252cd4e64da59a6a811a2b9ada1/shared/Events.cpp#L74) declares CdeclEvent at 0x53E981, PRIORITY_AFTER, void().
- [injector.hpp lines 531–541](https://github.com/juicermv/plugin-sdk/blob/3aee1bfbfac78252cd4e64da59a6a811a2b9ada1/injector/injector.hpp#L531-L541) MakeCALL reads previous target, writes CALL, returns previous target.
- [hooking.hpp lines 345–443](https://github.com/juicermv/plugin-sdk/blob/3aee1bfbfac78252cd4e64da59a6a811a2b9ada1/injector/hooking.hpp#L345-L443) manager captures previous function, chains callbacks, static manager instance. 
- [hooking.hpp lines 55–98](https://github.com/juicermv/plugin-sdk/blob/3aee1bfbfac78252cd4e64da59a6a811a2b9ada1/injector/hooking.hpp#L55-L98) restore writes saved bytes without comparing current bytes (unless save/restore disabled at build). Source comment explicitly warns about another hook at same address. This is a source-level risk, not a reproduced crash. Need exact compiled macro/archive audit.

If A installs before B, B may capture A and call A then original; if A is unloaded first, A's restore could overwrite B's patch, or B's captured pointer could become invalid. If save/restore disabled, dangling pointers remain a separate concern. Do not assume SDK's per-manager static instance is shared across independent ASIs. Do not enable Car Owner via blind chain; user must not remove Gas Station.

## Proposed rollout (not production approval)

1. Preserve current Gas Station. On a reviewed branch, design opt-in cooperative provider contract: version/size, game-thread registration and explicit detach, opaque subscription token bound to provider lifetime, no C++ objects across DLL boundary; provider must know lifecycle and own the dispatch point. Prefer capability lookup through known module/export only, no arbitrary pointer or manual injection. Host prototype success 1c13809 provides limited evidence.
2. Evaluate provider ownership: Core Plus eventually owns a verified tick and cooperating mods subscribe, OR optional bridge hosted by Gas Station with Core absent. Never allow both to own the same tick or subscribe twice. Standalone mod retains an independently verified fallback only when no provider owns the hook and runtime gates pass. If existing Gas Station has no compatible bridge and hook is already occupied, keep Car Owner native runtime inactive.
3. Resolve provider lifetime, deterministic initialization outside loader lock, registration after all modules load, thread/epoch correctness, shutdown coordination, optional absence/version mismatch, duplicate owner and stale tokens. Host handles are private trusted capabilities, not a malicious DLL security boundary. Native callback must not allocate or perform per-frame disk I/O unnecessarily.
4. Reconcile CORE-002/BOOT-001 and satisfy all mandatory pre-GTA gates, independent audit and explicit owner approval before Core Plus enters GTA. Do not modify existing mods or issue a test binary now. Car Owner portable development can continue.

Synthetic host tests on Windows x86 and portable Linux both passed for 1c13809. No actual SDK cross-DLL chain test, native hook, export, production deployment or game test. This decision prefers explicit interoperability; actual host placement remains open.
