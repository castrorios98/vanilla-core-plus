# COMPAT-011 · Contrato de propiedad de hooks

## Checkpoint 0. Alcance

Base COMPAT-010 `13a594baf1ab55196b10ba202b6513bdf1355f19`, rama `codex/compat-011-hook-ownership`. Instrucciones de Core y Hub, protocolo pre-GTA y evidencia de COMPAT-010 revisados. Se limitará el trabajo a fixtures del host. El solapamiento estático no acredita un orden o una composición válida para los módulos instalados. El contrato rechazará identidad, orden o titularidad desconocidos y reutilizará el callback de Traffic mediante un canal cooperativo. Sin acceso al juego, instalaciones, cambios de mods, D4 o merge. Turno libre según Hub. Todavía sin pruebas.

## Checkpoint 1. Contrato a validar

Se reutilizarán Gateway, TrafficFrameAdapter y NativeFrameClock. COMPAT-010 respalda el punto de proceso existente y el solapamiento con terceros. Sus hallazgos no bastan para una lista nativa admitida.

- La autorización requiere evidencia cooperativa en el hilo propietario, con identidad de build y cargador, publicación exclusiva desde la entrada de Traffic, aviso de reinicio acordado y cadena ordenada completa de cada sitio. El manifiesto de prueba es sintético. Una firma, un nombre de módulo o el prefijo de la cadena no conceden propiedad. Identidad y orden desconocidos, incompletos, duplicados y revisiones caducadas causan rechazo.
- Core recibe el tick desde el callback existente. No instala ni reescribe sites, no llama trampolines y no reclama los sitios de reinicio. El fixture representa los dos wrappers existentes de SilentPatch. La ruta de recuperación de carga conserva el segundo wrapper y abre una sola época.
- Al variar la prueba se suspende la publicación Core. Hasta confirmar la retirada de todos los callbacks se evita activar la ruta autónoma en paralelo. Sin Core autorizado, o después de la retirada, el callback existente conserva su entrega autónoma. La revalidación se hace entre callbacks con una revisión nueva. Cada frame usa la ranura canónica existente.

El host modelará autorización, rechazo y recuperación, y contará muestras, avisos, llamadas originales y wrappers. Los hechos nativos pendientes incluyen el emisor de evidencia, la compatibilidad de los módulos exactos y el orden de carga efectivo. Sin ejecuciones todavía.
