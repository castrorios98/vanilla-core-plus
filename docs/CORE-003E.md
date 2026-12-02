# CORE-003E — bounded parser mutation and sanitizer matrix

Adds reproducible mutation test: xorshift32 seed C0DEC003; 4096 PE + 4096 INI inputs from known-good fixtures, up to 8 bounded insert/delete/replace/truncate operations per input; all 512 prefix truncations of the PE fixture. On accepted PE, verify i386, nonzero image size and complete-file hash consistency; on rejected INI verify safe defaults, on accepted INI verify range/mode invariants. Not coverage-guided fuzzing and not proof of PE authenticity. The header fixture deliberately requires a 512-byte headers size; every shorter prefix is rejected.

CI adds Linux Debug ASan/UBSan with halt-on-error, Windows MSVC x86 Debug alongside existing jobs, and tests included in all jobs. Non-PIE sanitizer executables avoid address-layout collision on CI; no GTA code or game memory operations. Existing CORE-003D Linux/Windows Release CI passed at a57b4a3 (run 46963474680). New CI pending; no claim of sanitizer success until results verified.

Next: confirm exact matrix, document independent review scope and pre-GTA gates. Current branch remains unapproved for installation.
