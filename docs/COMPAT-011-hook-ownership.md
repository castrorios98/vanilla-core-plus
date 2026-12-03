# COMPAT-011 · Contrato de propiedad de hooks

## Checkpoint 0. Alcance

Base COMPAT-010 `13a594baf1ab55196b10ba202b6513bdf1355f19`, rama `codex/compat-011-hook-ownership`. Instrucciones de Core y Hub, protocolo pre-GTA y evidencia de COMPAT-010 revisados. Se limitará el trabajo a fixtures del host. El solapamiento estático no acredita un orden o una composición válida para los módulos instalados. El contrato rechazará identidad, orden o titularidad desconocidos y reutilizará el callback de Traffic mediante un canal cooperativo. Sin acceso al juego, instalaciones, cambios de mods, D4 o merge. Turno libre según Hub. Todavía sin pruebas.

## Checkpoint 1. Contrato a validar

Se reutilizarán Gateway, TrafficFrameAdapter y NativeFrameClock. COMPAT-010 respalda el punto de proceso existente y el solapamiento con terceros. Sus hallazgos no bastan para una lista nativa admitida.

- La autorización requiere evidencia cooperativa en el hilo propietario, con identidad de build y cargador, publicación exclusiva desde la entrada de Traffic, aviso de reinicio acordado y cadena ordenada completa de cada sitio. El manifiesto de prueba es sintético. Una firma, un nombre de módulo o el prefijo de la cadena no conceden propiedad. Identidad y orden desconocidos, incompletos, duplicados y revisiones caducadas causan rechazo.
- Core recibe el tick desde el callback existente. No instala ni reescribe sites, no llama trampolines y no reclama los sitios de reinicio. El fixture representa los dos wrappers existentes de SilentPatch. La ruta de recuperación de carga conserva el segundo wrapper y abre una sola época.
- Al variar la prueba se suspende la publicación Core. Hasta confirmar la retirada de todos los callbacks se evita activar la ruta autónoma en paralelo. Sin Core autorizado, o después de la retirada, el callback existente conserva su entrega autónoma. La revalidación se hace entre callbacks con una revisión nueva. Cada frame usa la ranura canónica existente.

El host modelará autorización, rechazo y recuperación, y contará muestras, avisos, llamadas originales y wrappers. Los hechos nativos pendientes incluyen el emisor de evidencia, la compatibilidad de los módulos exactos y el orden de carga efectivo. Sin ejecuciones todavía.

## Checkpoint 2. Fixture y reserva

Implementado un permiso de integración de un titular. Compara exactamente tres cadenas simbólicas ordenadas, las identidades sintéticas del build y del cargador, el publicador y la cobertura del aviso. Una revisión nueva se consume al examinarla; cambiar la prueba revoca el permiso y exige observar otra revisión. El host protege la retirada cooperativa y reutiliza la ranura de frame de COMPAT-008/009. Si el gateway se vuelve ambiguo al publicar, se vuelve al callback autónomo al confirmar la retirada. Cuando una baja queda ocupada, ambos caminos quedan suspendidos para ese frame y el siguiente callback reintenta la baja.

El host incluye un modelo fijo de wrappers SilentPatch alrededor de cada llamada original. Sólo el primer aviso abre la transición, aunque se ejecute el wrapper de recuperación. Las pruebas preparadas cuentan ambas cadenas, la publicación Core y las muestras autónomas. La comprobación de prueba es de tamaño fijo y contiene valores, no direcciones. El manifiesto de prueba no concede confianza a ningún módulo real. Se revisó que el único cambio de CMake esté en BUILD_TESTING Win32. Sin ejecuciones aún. Turno reservado para el nuevo host en Release y Debug, un job.
