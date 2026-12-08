# ADH-003 Integration Interface (FreeBuff provider selector)

## Provider interface
Implement an object with method `run(prompt: str) -> str` and attribute `name`.
On credit exhaustion raise RuntimeError containing "credits exhausted".

## Handoff flow
1. Save checkpoint via CheckpointStore.
2. On failure, load checkpoint, build compact_context, call next provider.
3. Use OperationDedup to avoid duplicate operations (key = task_id:step).

## Secrets
Use adh.secrets.dpapi_protect/unprotect on Windows for credential blobs; never store plaintext.

## Metrics
Use adh.metrics.measure_recovery to record recovery time and RAM.
