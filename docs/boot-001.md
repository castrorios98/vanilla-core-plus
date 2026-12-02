# BOOT-001 bootstrap and executable inspection

## Initialization contract

The ASI exports `InitializeASI` and does not call it from `DllMain`. Ultimate ASI Loader is the verified loader contract for this branch: at source revision [`3444a8a9be09f1d7da2a215e5619849007bac18c`](https://github.com/ThirteenAG/Ultimate-ASI-Loader/tree/3444a8a9be09f1d7da2a215e5619849007bac18c), the plugin manager loads an ASI and invokes its `InitializeASI` export, and the official plugin template documents the callback as outside the loader lock. Its plugin manager is reached through the loader's startup path. The Windows smoke test calls the export from a normal test-process thread after `LoadLibraryW` returns.

Mod Loader is not treated as an ASI bootstrapper. At source revision [`c44a5bdbf2e56223ca0023f25d4d2d1d996ec9b5`](https://github.com/thelink2012/modloader/tree/c44a5bdbf2e56223ca0023f25d4d2d1d996ec9b5), its `DllMain` calls `Loader::Patch`; its `WinMain` hook later calls `Loader::Startup`. The source has no `InitializeASI` callback, and its own setup requires Ultimate ASI Loader. This branch therefore has no fallback initialization from another loader's `DllMain`. The verified contract is tied to the cited source revision; no released loader binary or version was available here to claim broader runtime compatibility.

## Inspection behavior

- `InitializeASI` runs at most once even if called concurrently. `DllMain` only disables thread notifications. The callback stores one fixed-size diagnostic in the existing in-memory bounded log; `VcpGetBootstrapLog` copies it into a caller-provided bounded buffer. It writes no files.
- The process executable path comes from `GetModuleFileNameW(nullptr, ...)`. The executable is opened read-only with sharing enabled, mapped read-only, and limited to 32 MiB and 1023 path characters.
- The PE32 parser accepts only i386 images and validates DOS/NT signatures, `e_lfanew`, optional-header type and length, section count, image/header sizes, and the complete section table before reading fields. Range checks use subtraction before addition.
- The fingerprint contains the PE timestamp, `SizeOfImage`, checksum, and SHA-256 of the entire file. No fingerprint is embedded or fabricated.
- A structurally valid but not approved executable reports `UnrecognizedBuild`; file or PE inspection failures report `InspectionFailed`. There are currently no approved builds, so no game behavior is enabled.

## Tests and limits

Portable tests include SHA-256 known-answer vectors and synthetic PE32 fixtures for accepted headers, truncated input, invalid signatures, unsupported machines and optional headers, invalid section counts, and truncated section tables. Windows x86 CI additionally starts a short-lived host process, loads the built `.asi`, checks that loading did not initialize it, invokes the export concurrently, validates the read-only unknown-build result and bounded diagnostic, and unloads the module.

These are API and source-contract checks, not an in-game test with an installed Ultimate ASI Loader or a genuine GTA executable. They do not prove compatibility with a specific released loader binary or game build. There is no process-memory access, hook, patch, thread creation by the ASI, or game initialization.

## Rollback

Remove only `VanillaCorePlus.asi` if a local smoke-test copy was installed. This change writes no game files, settings, or saves.
