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

## Checkpoint 3. Validación y cierre

Código probado con checkout limpio `4f498e86e70eb8f2cca18647aab1a4210f1437f3`. MSVC 19.44.35230.0, CMake 3.31.6-msvc6, SDK 10.0.26100.0, Visual Studio 2022 Win32, `BUILD_TESTING=ON`, `VCP_BUILD_ASI=OFF`. Se construyó sólo `vcp_hook_ownership_host` en serie. CTest filtró ese nombre. **Release 1/1 (0,08 s) y Debug 1/1 (0,06 s)**, salida 0. El manifiesto registra las 16 pruebas anteriores más la nueva. Las anteriores no se volvieron a ejecutar.

- **Permiso.** Rechazó build y loader incorrectos, publicador desconocido, aviso ausente, cadena duplicada, eslabón extra, orden incorrecto, pérdida del segundo wrapper y prueba caducada. También revocó un cambio con la revisión vigente. Otro intento de conectar quedó bloqueado mientras existía un permiso o una retirada pendiente.
- **Cadena y entrega.** Los dos wrappers simulados conservaron su secuencia antes → original → después. El recorrido de recuperación no produjo una segunda época. Con Core y en autónomo hubo exactamente una muestra por frame aceptado con ruta disponible. Repetir el mismo contador durante el relevo no duplicó la muestra.
- **Recuperación.** Sin Core o con cadena denegada funcionó el callback autónomo. Un fallo forzado de retirada suspendió un frame. La baja se reintentó antes de reanudar. Un proveedor rival hizo ambiguo el despacho y el callback recuperó la muestra del mismo frame tras completar la baja, sin una segunda publicación. Se volvió a conectar sólo con una revisión nueva.

| Configuración | Host verificado | SHA-256 local |
| --- | --- | --- |
| Release | PE32/i386 | `7884498C9AD94A49449C37EA9B4FA15D0BA92C8CA12ABAADE08E6310386B1AC9` |
| Debug | PE32/i386 | `831CD84E1D19D442EED2E1652074CC420F6B694E2A262E65221040CBED8A95FD` |

Cero ASI en el build. Turno liberado. El permiso es un contrato cooperativo de un hilo y presupone un productor autorizado que entrega la evidencia actual y serializa los cambios. Los identificadores son simbólicos y el host no valida módulos nativos, memoria o código de SilentPatch en ejecución. Falta ese productor y el manifiesto admitido para el candidato real, así como las comprobaciones de propiedad efectiva, loader y el resto de la puerta pre-GTA. Sin GTA, nuevos hooks, instalación, eliminación de mods, D4 ni merge.
