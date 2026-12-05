# NATIVE-001 — contrato de integración nativa con puerta de acreditación

**Estado:** infraestructura ejecutada e integrada en `vcp_core`. **No contiene direcciones, firmas ni bytes esperados del juego.** Ningún componente está enganchado a GTA.

## 1. Qué se reutiliza

| Infraestructura existente | Uso en NATIVE-001 |
| --- | --- |
| `executable_identity.hpp` (`ExecutableFingerprint`, `SupportedBuild`, `matchesFingerprint`) | La admisión exige que la huella observada coincida con el build esperado. |
| `module_adapters.hpp` (`SignatureAccreditation{accredited, profile_id}`) | Sin acreditación y sin `profile_id != 0` no hay admisión. |
| `patch_registry.hpp` (`reserve`) | Propiedad por rango: un segundo módulo no puede escribir los mismos bytes ni solaparse. |
| `config` + adaptadores | La cadena configuración → adaptador → binding se prueba de extremo a extremo en N08. |

Se añadió **una** operación a `PatchRegistry`: `release(address, patch_id, owner)`. Sin ella, un intento fallido (bytes esperados distintos, lectura o escritura fallida) dejaba el rango bloqueado para siempre y un rollback correcto no devolvía la propiedad. Ahora toda falla posterior a la reserva libera el rango, y un `uninstall` correcto también.

## 2. Flujo de `install`

```text
¿admitido?            no -> NotAdmitted
¿sitio válido?        no -> InvalidSite   (dirección 0, longitud 0 o >32,
                                           punteros nulos, patch_id vacío)
¿rango libre?         no -> OwnershipConflict
¿bytes esperados?     no -> ExpectedBytesMismatch   (no se escribe nada)
¿escritura correcta?  no -> WriteFailed
                        -> Ok, originales guardados
```

Cualquier fallo después de reservar libera la reserva. La memoria solo se toca en el último paso.

## 3. Flujo de `uninstall`

```text
¿instalado por este binding y misma memoria?  no -> NotInstalled
¿los bytes siguen siendo los que escribimos?  no -> ForeignModification
                                                   (no se pisa el cambio ajeno)
¿restauración correcta?                       no -> WriteFailed
                                                 -> Ok, reserva liberada
```

## 4. Consumidores nativos: candidatos, no acreditados

Nombres de símbolos públicos de Plugin-SDK / gta-reversed que un adaptador futuro necesitaría. **Ninguno tiene dirección ni firma verificada en esta sesión**, por lo que no se ha creado ningún adaptador ni hook.

| Componente | Punto de consumo candidato | Estado |
| --- | --- | --- |
| FPS-001 | paso de tiempo del motor (`CTimer`) aplicado en la desaceleración de vehículos | candidato; sin perfil |
| FIX-001 | contador de tiempo de juego usado por el reloj | candidato; sin perfil |
| MEM-001 | presupuesto de streaming (`CStreaming`) y su cola de peticiones | candidato; sin perfil |
| STREAM-001 | `CStreaming` request/load/unload | candidato; sin perfil |
| LIMIT-001 | capacidad de la lista de entidades | candidato; sin perfil |
| RENDER-001 | paso de dibujo de luces lejanas/coronas | candidato; sin perfil |
| RENDER-002 | `RwRenderStateSet` alrededor del alpha-test | candidato; sin perfil |

Contraste con las fuentes upstream: Plugin-SDK y gta-reversed dan **nombres y firmas**, no offsets válidos para el ejecutable 1.0 US concreto del usuario. Un offset solo es utilizable con la huella exacta verificada; por eso la puerta es la huella, no el nombre.

## 5. Pruebas reales (Release)

```text
NATIVE-001: ok - 72 checks, 0 failed
```

| Suite | Qué fija |
| --- | --- |
| N01 | Sin acreditación, `profile_id = 0` o huella distinta no hay admisión; `install` devuelve `NotAdmitted`. |
| N02 | Instalación correcta, bytes escritos, propiedad registrada, rollback exacto, segunda instalación tras liberar. |
| N03 | Bytes esperados distintos → `ExpectedBytesMismatch` sin escribir; lectura fallida → `ReadFailed`; ambos liberan la reserva. |
| N04 | Segundo módulo y rango solapado → `OwnershipConflict`. |
| N05 | Modificación ajena tras instalar → `ForeignModification` sin pisar; tras restaurar nuestros bytes, rollback limpio. |
| N06 | Siete sitios inválidos rechazados. |
| N07 | Escritura fallida → `WriteFailed`, sin estado; reintento sano funciona. |
| N08 | INI → adaptador `Active` → binding sobre memoria sintética → valor a 30 FPS → rollback. |

## 6. Límites explícitos

- **Sin direcciones reales.** Ni una. El binding es agnóstico al contenido.
- **Sin `VirtualProtect`.** La memoria es una interfaz abstracta; el adaptador Win32 (protección de página, flushing de caché) no está escrito ni probado.
- **Un sitio por binding.** Un adaptador con varios parches necesita un binding por sitio o una generalización que aún no existe.
- **Sin detección de otros mods.** Si otro mod escribe *encima* después y luego restaura, la verificación de bytes de la salida no lo detecta: solo detecta cambios presentes en el momento del `uninstall`.
- **Sin GTA ni Win32 x86.** Todo se ejecutó en WSL x86-64 con memoria sintética.
- **Sin perfil acreditado** no hay ningún componente nativo activo; los adaptadores siguen en `Disabled/Blocked/Prepared`.

## 7. Siguiente paso

Obtener la huella del ejecutable 1.0 US autorizado (SHA-256, timestamp PE, tamaño de imagen) y los bytes de los sitios candidatos, verificar la firma de cada uno, y solo entonces implementar el adaptador Win32 con `VirtualProtect` y un binding por sitio.
