# RENDER-001 — luces lejanas y LOD (Project2DFX)

**Estado:** CANDIDATO PORTABLE EJECUTADO E INTEGRADO EN `vcp_core`. Selecciona qué luces ya conocidas dibujar y con qué LOD; **no renderiza**, no crea entidades, no lee memoria del juego, no consulta el mundo y no está llamado desde el ASI.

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

Entorno: `g++ 13.3.0` (WSL Ubuntu 24.04), `-O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror`, CMake 3.28.3.

```text
CONFIGURE_EXIT=0  BUILD_EXIT=0
RENDER-001: ok - 388 checks, 0 failed
RUN_EXIT=0
R10 selection cost: 3.03 ns/light over 512 000 lights
```

| Suite | Qué fija |
| --- | --- |
| R01 | Configuración válida y 17 rechazos: NaN/inf, cull ≤ pleno, orden de LOD, FOV, tamaños, presupuesto 0/257. Una configuración rechazada no altera la anterior. |
| R02 | 100/200/350 m visibles con LOD 0/1/2 y alfa esperada; 451 m fuera; 450 m con alfa 0 no se dibuja. |
| R03 | 18 distancias: alfa y tamaño nunca aumentan, LOD nunca baja, tamaño dentro de [1, 32] px. |
| R04 | Detrás de cámara y fuera de FOV horizontal se descartan; una coordenada NaN nunca se dibuja. |
| R05 | Presupuesto 8 con 100 luces visibles: 8 salidas en orden de entrada, 92 descartadas por presupuesto. |
| R06 | Capacidad de salida 3 y presupuesto 256 respetados; argumentos nulos/vacíos a cero; > 65 535 luces se rechaza en vez de truncar el índice. |
| R07 | Corona sub-píxel y `intensity=0` no se dibujan; radio enorme se limita a 32 px. |
| R08 | Dos ejecuciones idénticas producen exactamente la misma salida. |
| R09 | 10 000 luces: cada una se clasifica una sola vez, `sqrt` solo para las que pasan cull y presupuesto. |
| R10 | Banco de 512 000 luces: 3,03 ns/luz medidas; guarda amplia de 1000 ns/luz para detectar asignaciones u ordenaciones accidentales. |

## 5. Límites explícitos

- **No dibuja.** No hay vértices, texturas, blending ni estados RenderWare; el adaptador de dibujo no existe.
- **No consulta el mundo.** Recibe luces ya conocidas: no descubre farolas, no lee IPL/IDE ni decide streaming.
- **Sin niebla, clima ni hora.** El fade es puramente geométrico; Project2DFX reduce densidad con niebla y madrugada, y eso aquí no está modelado.
- **LOD es una etiqueta.** No intercambia modelos ni cambia el asset; eso requiere el sistema de LOD del motor.
- **Sin histéresis.** Un objeto justo en un umbral puede cambiar de LOD al moverse la cámara; no se probó parpadeo.
- **Rendimiento no medido en GPU.** 3,03 ns/luz es coste de CPU del selector; no se midió en GTA ni en una RX 550 a 1080p.
- **GPL-3.0 respetada por no reutilización**, no por atribución de código.

## 6. Siguiente paso

Adaptador de dibujo por lotes (un buffer de quads reutilizado, sin asignaciones por frame) con estados RenderWare restaurados, integrado con la niebla del juego; después, verificación de distancias y LOD en el ejecutable autorizado.
