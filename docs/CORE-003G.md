# CORE-003G — lifecycle repetition and boundary checks

Expanded isolated smoke host to warm up then run 20 additional load/initialize/unload cycles, each with eight concurrent initializers, status reset, bounded log/truncation and zero-capacity checks, idempotent reinitialization, checked FreeLibrary. CTest timeout 60 seconds. Log handle counts before/after as measurements only; no arbitrary leak threshold or claim of leak-free behavior. Tests still do not exercise actual UAL binary or GTA.

SHA-256 known-answer vectors at 55/56/63/64/65/1000/1,000,000 repeated 'a' bytes, generated with Python hashlib independently of C++ implementation; retain existing empty and abc vectors. Verify one-byte PE fixture mutation changes fingerprint. Metric nextafter boundaries around 1000/30 and NaN. Patch registry left/right overlap and different owner conflict with preserved count.

CI pending; previous CORE-003E matrix passed all four jobs. No native memory changes or approval. Need inspect measured host counts and exact new matrix. Remaining gates include independent audit, actual compatible loader host outside GTA, artifact identity and user approval before any game test. Native patching remains a separate future gate.
