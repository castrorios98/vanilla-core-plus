# Auditoría de rutina — 2026-12-01 (Costa Rica)

Base revisada: main 7015c6b1; core-002 2310ccec; boot-001 21c7b3e6; vis-002 1c15a375; issues #1–7.

README main dice planificación, ramas de investigación/diagnóstico existen; no confundir con ASI aprobado. VIS-002 documenta Project2DFX SALodLights.cfg DistantTraffic=2 frente a 1; A/B reversible pendiente, causa no confirmada. Priorizar PERF-001 baseline repetible (frametime p95/p99, RAM/VRAM, carga HDD), BOOT/CORE revisión x86, signatures fail-closed, ownership de parches y rollback, coexistencia SilentPatch/MixSets/OLA/Framerate Vigilante. Ningún módulo debe duplicar autoridad de Traffic, GPS, Physics o Gas Station. No expandir límites, tocar render o sustituir mods sin medir; mantener desactivación individual y logs acotados.

Alcance: revisión documental y estática focalizada de los archivos consultados; no compilación, pruebas nuevas en GTA ni certificación de compatibilidad. No cambios funcionales ni merge. Los resultados históricos se atribuyen a sus informes. Mantener cada hallazgo como pendiente hasta reproducir y validar; registrar evidencia en el Hub.
