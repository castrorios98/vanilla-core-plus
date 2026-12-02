# CORE-001 foundation

## What this build does

- Builds a C++17 core library, portable tests, and an optional Windows x86 `.asi`.
- Provides bounded parsing for a centralized INI schema, a fixed-capacity log buffer, a bounded frame-time window with median/p95/p99 and stall counts, exact executable-fingerprint matching primitives, and a patch-site ownership registry.
- Builds an ASI entry point whose `DllMain` only calls `DisableThreadLibraryCalls`. It performs no file I/O, thread creation, logging, INI parsing, game API calls, memory reads, or patch installation.
- The INI and core APIs are not wired into runtime startup. `Active` is accepted as a configuration value for schema testing but does not activate any feature in this build.

## Fail-closed boundary

The fingerprint matcher requires PE machine, timestamp, image size, checksum, and SHA-256 to all match a caller-supplied supported-build record. There is intentionally no built-in GTA SA record: the exact clean 1.0 US executable was not available to independently fingerprint. This is not yet a runtime executable scanner or a claim that the target is recognized. Do not add a build record based on version text, executable filename, or guessed values.

The ownership registry is a coordination primitive, not a patch engine. There are no patch definitions or writes in this build. Before any hook is proposed, the project still needs a reviewed startup mechanism that runs outside the Windows loader lock, validated target fingerprint, expected-byte manifest, before/after disassembly, collision checks, and rollback plan.

## Configuration

`VanillaCorePlus.ini.example` shows the bounded parser schema. Input is capped at 16 KiB, lines at 256 bytes, module states are limited to `disabled`, `diagnostic`, or `active`, and the frame-time window is 30–3600 samples. Unknown keys, duplicate keys, malformed entries, and invalid values are rejected rather than silently defaulted.

## Build and test

Use the CMake commands in the repository README. The Windows CI job configures Visual Studio with `-A Win32`, builds the ASI and portable test executable, then runs CTest. The tests cover malformed/oversized INI input, duplicate configuration, exact fingerprint comparison and rejection, patch duplicate/conflict handling, bounded logging, and frame-time statistics.

## Installation and rollback

This foundation is not a game-ready diagnostic plugin: no safe in-game initialization callback is established and telemetry is not connected to the game. Do not deploy it to a game installation yet. If a locally built `.asi` has been copied for loader smoke testing, rollback is to remove only `VanillaCorePlus.asi` and its `VanillaCorePlus.ini`; the ASI makes no game or save-file modifications.
