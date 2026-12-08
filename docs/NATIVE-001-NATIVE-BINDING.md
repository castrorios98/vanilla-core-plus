# NATIVE-001 — contrato de integración nativa con puerta de acreditación

**Estado:** infraestructura sintética integrada en `vcp_core`. El resultado Win32 vigente y las condiciones de admisión están en [CODEX-CORE-001](CODEX-CORE-001.md).

## 1. Qué se reutiliza

| Infraestructura existente | Uso en NATIVE-001 |
| --- | --- |
| `executable_identity.hpp` (`ExecutableFingerprint`, `SupportedBuild`, `matchesFingerprint`) | La admisión exige huella i386 con digest no vacío y tamaño de imagen distinto de cero, y coincidencia exacta con el build esperado. |
| `module_adapters.hpp` (`SignatureAccreditation{accredited, profile_id}`) | Sin acreditación y sin `profile_id != 0` no hay admisión. |
| `patch_registry.hpp` (`reserve`) | Propiedad por rango: un segundo módulo no puede escribir los mismos bytes ni solaparse. |
| `config` + adaptadores | La cadena configuración → adaptador → binding se prueba de extremo a extremo en N08. |

`PatchRegistry::release(address, patch_id, owner)` permite devolver la propiedad tras una restauración confirmada, un rechazo previo a la escritura o una escritura fallida que dejó intactos los bytes originales. Una escritura parcial o incierta mantiene la reserva en cuarentena.

## 2. Flujo de `install`

```text
¿admitido?            no -> NotAdmitted
¿sitio válido?        no -> InvalidSite   (dirección 0, longitud 0 o >32,
                                           punteros nulos, patch_id vacío)
¿rango libre?         no -> OwnershipConflict
¿bytes esperados?     no -> ExpectedBytesMismatch   (no se escribe nada)
¿reemplazo verificado? sí -> Ok, originales guardados
¿falló y sigue original? sí -> WriteFailed, reserva liberada
                         -> Quarantined, reserva retenida
```

El binding copia los bytes esperados antes de llamar al proveedor. El host debe mantener la asociación entre perfil y sitio y excluir lectores y escritores externos durante instalación y restauración.

## 3. Flujo de `uninstall`

```text
¿instalado por este binding y misma memoria?  no -> NotInstalled
¿los bytes siguen siendo los que escribimos?  no -> ForeignModification
                                                   (no se pisa el cambio ajeno)
¿restauración verificada?                     sí -> Ok, reserva liberada
¿falló y sigue el reemplazo?                  sí -> WriteFailed, reserva retenida
                                                 -> Quarantined, reserva retenida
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

## 5. Pruebas originales (Release)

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
- **Host sintético.** La suite original se ejecutó en WSL x86-64. CODEX-CORE-001 registra también la validación Win32 x86.
- **Sin perfil acreditado** no hay ningún componente nativo activo; los adaptadores siguen en `Disabled/Blocked/Prepared`.

## 7. Siguiente paso

Obtener la huella del ejecutable 1.0 US autorizado (SHA-256, timestamp PE, tamaño de imagen) y los bytes de los sitios candidatos, verificar la firma de cada uno, y solo entonces implementar el adaptador Win32 con `VirtualProtect` y un binding por sitio.
