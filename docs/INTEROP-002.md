# INTEROP-002 — synthetic two-DLL host

INTEROP-001 CI had no run because the inherited workflow only watched main/core-001/core-002; corrected branch filter to include chatgpt/interop-*.

Add test-only C ABI, version/size negotiation, two separately loaded client DLLs and isolated Windows x86 host. Tests both load orders, bad version/size, absent API, duplicate owner, once-per-sequence, explicit detach before unload, reload, removal of either client. Adapter has bounded stable storage. No production exports; no native GTA hook, SDK hook chain, loader-lock work or dependency changes. Callback/unload correctness only under explicit same-thread cooperative contract; host does not protect against rogue DLLs or asynchronous unload. On failing test process exits without further dispatch. Neither client can claim another owner's ID through the public test attach path; host API itself is trusted, not an authentication boundary. No native original CALL tested here. CI queued, results not yet known.

Next: inspect Gas Station exact dependency and create independent SDK-style chain fixture; reconcile Core architecture under mandatory pre-GTA gates before any runtime use.
