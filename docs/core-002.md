# CORE-002: patch registry and configuration

## Base and branch

- Base: `39371637008bbf4a9efe2f3cbafee14ee2042d7e` (CORE-001)
- Branch: `core-002`
- No game hooks, patch writes, fingerprints, or process-memory access were added.

## Patch ownership contract

Claims use half-open byte ranges `[address, address + length)`. A zero address,
zero length, arithmetic overflow, empty/oversized identifier, or identifier
containing an embedded NUL is invalid. The fixed capacity remains 64 claims.
Only an identical range, patch ID, and owner is a duplicate; any partial,
contained, or containing overlap conflicts. Identifiers remain unique across
the registry even when their ranges do not overlap. Adjacent ranges do not
overlap. Operations remain mutex-protected.

## INI schema

`[Core] SchemaVersion=1` is required. Unknown versions and safety-sensitive
unknown keys fail closed. UTF-8 BOM at the start and CRLF line endings are
accepted. Full-line `;` and `#` comments are ignored. Inline comments start
at `;` or `#` only when the marker is preceded by a space or tab; an adjacent
marker remains part of the value and causes validation failure. Input remains
limited to 16 KiB and each raw line to 256 bytes. Error messages are static
short string views; line number and enum identify the failure without dynamic
diagnostic allocation.

## Verification

The suite adds range overlap/containment, arithmetic boundaries, invalid
identifiers, concurrent duplicate reservations, schema/inline-comment/BOM/
CRLF validation, and exact input/line limits. Portable Linux and Windows x86
CI compile and run the test executable. CI results are recorded after the
branch workflow completes.

## Limitations

This is still an ownership registry only: it neither reads nor changes game
memory. It does not choose patch addresses or authorize a patch.
