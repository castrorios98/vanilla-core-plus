# RENDER-001 — luces lejanas y LOD (Project2DFX)

**Estado:** IMPLEMENTADO (LOD-003, rama `kilo/core-lod-003`). Selector de luces lejanas con estado persistente por frame en `vcp_core`: presupuesto total fijo (activos + salientes), admisión aplazada, identidad estable y deduplicación, selección determinista con exceso de presupuesto, reloj doble, atenuación smoothstep por distancia, invalidación de posición/visibilidad, hash de cotas acotadas y sin asignaciones por frame. No renderiza, no crea entidades, no lee memoria del juego, no consulta el mundo y no está llamado desde el ASI.

## 1. Fuentes y licencias

| Dato | Valor |
| --- | --- |
| Repositorio | [`ThirteenAG/III.VC.SA.IV.Project2DFX`](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX) |
| Commit de referencia | `0d16c6bb155f4a5fee55f9e82d03c9f343db2324` (fijado por VIS-002) |
| Licencia | **GPL-3.0** |
| Rama actual observada | `master` en `b12da1f` (2026-12-04), solo para confirmar que el proyecto sigue activo |

**Reutilización:** ninguna. GPL-3.0 no permite incorporar código a este proyecto sin cambiar su licencia, así que la implementación es independiente y se basa solo en el comportamiento documentado por VIS-002: simulación separada de luces/impostores lejanos, fades por distancia y FOV, y distancias de configuración independientes del draw distance del motor.

## 2. Funcionalidad elegida (y la que se descarta)

Se implementa el **selector de luces lejanas**: dado un conjunto de luces ya existentes (posiciones, radio, intensidad, modelo, grupo) y una cámara, decide cuáles dibujar, con qué LOD y con qué alfa/tamaño.

Se descarta deliberadamente la **simulación de tráfico lejano** de Project2DFX (nodos de ruta, carriles, impostores de vehículos): exige datos de mundo, assets y una capa de simulación que no puede validarse sin el ejecutable y que aumentaría CPU y memoria. El selector cubre el caso de luces (farolas, semáforos, ventanas) sin duplicar el sistema de tráfico.

## 3. Modelo

```text
d² = |luz − cámara|²                       (una vez por luz, sin sqrt)
cull si d² > cull_m²                        (NaN también se descarta)
cull si forward ≤ 0 o |lateral| > forward·tan(FOV/2)
presupuesto: se aplica ANTES de la raíz cuadrada
alpha = 1 en d ≤ full; 1 − t² en el tramo; t = (d − full)/(cull − full)
alpha *= intensidad, limitada a [0,1]
tamaño = ref_px · (radio/1.5) · (full/d), limitado a max_corona_px
LOD 0 si d ≤ lod1; LOD 1 si d ≤ lod2; LOD 2 en el resto
```

Valores predeterminados (decisión del proyecto, **no** constantes verificadas del motor): brillo pleno 120 m, cull 450 m, LOD 180/320 m, medio FOV horizontal 55°, corona de referencia 6 px a 1080p, mínimo 1 px, máximo 32 px, presupuesto 64 luces.

Decisiones de coste:

- **Sin asignación ni ordenación.** Todo vive en buffers del llamador; la salida conserva el orden de entrada (determinista).
- **Raíz cuadrada solo para lo dibujable.** El presupuesto se comprueba antes de `sqrt`, así que una ciudad con miles de luces fuera de alcance cuesta un producto escalar por luz.
- **Cull de frustum con dos productos escalares**, sin matrices ni raíces.
- **Tope de relleno** (`max_corona_px`) para que una luz cercana no genere un sprite gigante que consuma fill rate en una RX 550.

## 4. Pruebas reales (Release, comprobaciones activas)

Entorno de este host: Windows x86_64, MSVC 19.44 (Release, `/O2 /DNDEBUG /W4 /WX`), CMake 3.28.3.
No hay cadena de compilación x86 ni motor de juego en este host; las pruebas son portables y no tocan GTA.

```text
CONFIGURE_EXIT=0  BUILD_EXIT=0
vcp_lod003_tests: ok - 310 checks, 0 failed
```

| Suite | Qué fija |
| --- | --- |
| L01 | Configuración válida y rechazos: NaN/inf, cull ≤ pleno, orden de LOD, FOV, tamaños, fade-out, budget 0/257. Una configuración rechazada no altera la anterior. |
| L02 | Identidad estable entre frames: mismo id conserva su slot y no se admite dos veces. |
| L03 | Atenuación smoothstep por distancia: alfa 1 en pleno, 0 en cull, monotonía, punto medio 0.5; el cull exacto no dibuja y libera su slot. |
| L04 | Deduplicación dentro de un frame: mismo id se admite una vez (primera entrada), determinista al repetir. |
| L05 | Exceso de presupuesto con permutaciones: se admiten los primeros N por orden de entrada, sin duplicados, determinista. |
| L06 | Luces NaN/inf nunca se dibujan ni filtran a la salida. |
| L07 | Saturación con fade: presupuesto lleno aplaza la admisión; las salientes ocupan su slot mientras se desvanecen y lo liberan al terminar, admitiendo la aplazada. |
| L08 | Pérdida de elegibilidad: una luz retirada se desvanece en vez de desaparecer y su slot se libera. |
| L09 | 30 / 40 / 60 FPS: coste de selección por frame muy por debajo del presupuesto de frame en los tres casos; sin asignaciones ni ordenación accidentales. |
| L10 | Peor caso de hash (ids colidentes): selección correcta, sin duplicados y acotada. |
| L11 | Sin asignaciones de memoria por frame (contador de `operator new` invariante en dos frames consecutivos). |

Coste medido (selección, CPU): ~105 ns/luz, ~0.027 ms/frame con 256 luces y presupuesto 64, muy por debajo del presupuesto de frame a 30/40/60 FPS.

## 5. Límites explícitos

- **No dibuja.** No hay vértices, texturas, blending ni estados RenderWare; el adaptador de dibujo no existe.
- **No consulta el mundo.** Recibe luces ya conocidas: no descubre farolas, no lee IPL/IDE ni decide streaming.
- **Sin niebla, clima ni hora.** El fade es puramente geométrico; Project2DFX reduce densidad con niebla y madrugada, y eso aquí no está modelado.
- **LOD es una etiqueta.** No intercambia modelos ni cambia el asset; eso requiere el sistema de LOD del motor.
- **Sin histéresis.** Un objeto justo en un umbral puede cambiar de LOD al moverse la cámara; no se probó parpadeo.
- **Rendimiento no medido en GPU.** ~105 ns/luz es el coste de CPU del selector medido en este host; no se midió en GTA ni en una RX 550 a 1080p.
- **GPL-3.0 respetada por no reutilización**, no por atribución de código.

## 6. Siguiente paso

El selector es portable y candidato. Su integración en GTA (adaptador de dibujo por lotes, estados RenderWare, niebla del juego) queda para una etapa autorizada; este trabajo no instala hooks, no modifica el ejecutable y no se prueba en GTA, tal como requiere el protocolo pre-GTA.
