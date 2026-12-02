# CORE-003D — synthetic patch ownership safety fixture

Tests-only model owns a 256-byte array; no process pointers, game addresses, VirtualProtect, native writes, or production linkage. It models bounded nonoverlapping claims, monotonic claim tokens, exact expected-byte check before apply, exact replacement-byte check before restore, refusal to release applied claim, stale-token rejection and capacity/bounds. Simulate external changes and verify mismatch leaves entire buffer unchanged. Adjacent ranges accepted. No-op sites rejected.

Important distinction: this does not implement a real patch manager, atomic multi-byte writes, page protection, cache flush, exception recovery, partial-write rollback, concurrency, or proof that identical bytes still belong to us. Identical-byte ABA remains a concern. Future native patching would need separate review and stronger ownership/lifecycle proof; do not convert this fixture directly into arbitrary address writes. Existing CORE-002 registry unchanged; no GTA approval.

CORE-003C Windows x86 and Linux CI verified successful at 32a5775, [run 46962357394](https://github.com/castrorios98/vanilla-core-plus/actions/runs/46962357394). New fixture CI pending. Next: synthetic batch failure/recovery and sanitizers, independent audit of exact combined candidate.
