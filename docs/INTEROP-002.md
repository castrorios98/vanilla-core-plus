# INTEROP-002 — synthetic two-DLL host

INTEROP-001 CI had no run because the inherited workflow only watched main/core-001/core-002; corrected branch filter to include chatgpt/interop-*.

Add test-only C ABI, version/size negotiation, two separately loaded client DLLs and isolated Windows x86 host. Tests both load orders, bad version/size, absent API, duplicate owner, once-per-sequence, explicit detach before unload, reload, removal of either client. Adapter has bounded stable storage. No production exports; no native GTA hook, SDK hook chain, loader-lock work or dependency changes. Callback/unload correctness only under explicit same-thread cooperative contract; host does not protect against rogue DLLs or asynchronous unload. On failing test process exits without further dispatch. Duplicate active IDs are rejected, but clients choose their own IDs and have access to trusted host functions. The test ABI is not an authentication or security boundary; a malicious or buggy client could request removal of another ID. No native original CALL tested here. CI queued, results not yet known.

Next: inspect Gas Station exact dependency and create independent SDK-style chain fixture; reconcile Core architecture under mandatory pre-GTA gates before any runtime use.

Verified CI for 1c13809: [Ubuntu portable and Windows MSVC x86](https://github.com/castrorios98/vanilla-core-plus/actions/runs/46959017484) both successful, including the synthetic DLL host in the Windows CTest suite. This validates cooperative host behavior, not actual GTA integration.
