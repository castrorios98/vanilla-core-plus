# CORE-003B — transactional parser and 30 FPS metrics

Static review (Claude 2026-12-01) correctly identified partially populated config after errors. Parse into local staged Config, publish only on complete success including required schema. Rejected results retain safe default Config (Diagnostics diagnostic only; all active modules disabled, default window 300). Tests cover later unknown/duplicate/section/line/NUL errors and missing schema after active entry. No runtime module activation.

FrameTimeWindow now supports an explicit bounded capacity (30–3600), defaults to 300 to match Config, rejects invalid sizes without state change, clears samples on successful size changes only. Nominal threshold is exactly 1000.0/30.0 ms; an exact 30 FPS sample no longer counts as over threshold. Regression tests cover nominal sample, ring rollover, bounds and history. Existing stats name retained for compatibility. Runtime caller must explicitly apply validated config; no gameplay metric collection or performance measurement claimed. Same-thread contract. Snapshot sort/stack and log copy remain pending profiling.

Combined bootstrap integration CORE-003A previously passed Linux; Windows was still running at preparation. CI for this change pending. No native hooks, patches, approved fingerprint or deployment.
