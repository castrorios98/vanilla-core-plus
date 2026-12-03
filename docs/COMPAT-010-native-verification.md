# COMPAT-010 · Verificación estática del candidato nativo

## Checkpoint 0. Alcance

Base exacta COMPAT-009 `235c3c6f7fab1bcf5f9a62a24ced4a4cc7a40938` y rama `codex/compat-010-native-verification` verificadas. Se consultaron AGENTS, WORKFLOW, TASKS, PROJECTS, el informe anterior y las puertas pre-GTA. La autorización actual limita el acceso a lectura de archivos instalados. Se localizó un directorio candidato por nombre, sin abrir aún el ejecutable. Se comprobará identidad PE, las llamadas y el reloj, y se distinguirá evidencia de disco y posibles conflictos entre módulos. No se publicarán rutas privadas o copias de binarios. Sin compilación, ejecución, cambios en el juego, instalación ni merge.

## Checkpoint 1. Identidad del archivo y comprobación inicial

Se localizó el ejecutable instalado en un directorio que contiene el juego, sus cargadores y mods. El directorio homónimo de Program Files contiene un instalador y no se usó como candidato. El candidato `gta_sa.exe` mide **14.383.616 bytes** y su SHA-256 es `1DE2CD9805DDFF5E2ED76D1F36414CFFFCF3684AAE3DDCE703C5235096B347FA`. GNU objdump lo identificó como PE32/i386, base `0x00400000`, entrada `0x00824570`, sin directorio de firma y con secciones adicionales, incluida `.HOODLUM`. Windows no devolvió metadatos FileVersion/ProductVersion. La copia `gta_sa.exe.Backup` tiene igual tamaño y SHA-256 distinto `F01A00CE950FA40CA1ED59DF0E789848C6EDCF6405456274965885D0929343AC`. El nombre de la copia no acredita que sea una referencia limpia.

La primera lectura de instrucciones confirmó las llamadas directas en disco en el sitio de proceso `0x53E981 → 0x53BEE0` y reinicio `0x53C6DB → 0x53BCF0`. La secuencia también mostró la segunda llamada de reinicialización tras fallo de carga, en `0x53C76D`. Pendiente clasificar la variante exacta según la firma del SDK, contrastar el timer y la cobertura y auditar módulos. No se ejecutó ni cargó el ejecutable.
