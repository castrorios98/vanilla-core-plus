# vanilla-core-plus

## Continuidad documental — 2026-12-10

Conservar arquitectura modular y reglas de seguridad. Diagnóstico y evidencia de carga deben preceder a nuevas funciones.

El estado fechado del documento siguiente es una referencia histórica hasta contrastarlo con ramas, informes y decisiones posteriores. Sus requisitos siguen vigentes salvo sustitución explícita. No iniciar nuevas tareas durante la pausa de jornada.

# Vanilla Core Plus

Performance, stability and engine enhancements for GTA San Andreas 1.0 US (Windows x86).

## Mission
Preserve original visual identity and gameplay through a lightweight, modular, configurable foundation for Vanilla Plus. Independent project, not a redistribution of existing mods.

## Roadmap
1. Core and diagnostics: executable validation, configuration, patch ownership, frame times, memory and streaming counters.
2. Vehicle visibility: investigate distant transparent or poorly defined vehicles before applying fixes.
3. Render distance: independent entity categories, LOD and atmospheric consistency.
4. Streaming: measured memory budgets and reduced stalls.
5. Limits: validated, individually configurable engine capacity changes.
6. Framerate: precise pacing and verified timing fixes.
7. Lighting: distant lights and configurable effects.
8. Integration and regression testing.

## Engineering rules
- One ASI with independently controlled modules; no external background process.
- Fail closed on unsupported executable signatures or conflicting patches.
- No original game file modifications or mandatory heavy shaders.
- Preserve SilentPatch compatibility and avoid duplicate fixes.
- No third-party code imports before revision-specific license and attribution review.
- Do not remove existing mods until replacement behavior is validated.
- Measure performance and validate missions, saves, interiors and transitions before release.
- No automatic limit expansion or runtime structural memory changes without evidence of safety.

## Reference target
GTA SA 1.0 US, Windows x86, 1920x1080 at 30 FPS, modest GPU and HDD storage. Performance claims require measured evidence.

## Status
Planning only. No working ASI or validated compatibility or performance claims yet.

