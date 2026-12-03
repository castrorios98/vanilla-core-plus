# CORE-015 · Modelo host del productor cooperativo y aviso de reinicio

Encargo: issue #12 (comentario 7377613287). Rama `claude/core-015-cooperative-host`, base `main` @eec76a1. Sin fusiones, sin GTA, sin hooks nativos, sin ASI.

## Contrato revisado
- COMPAT-012 `docs/COMPAT-012-native-candidate.md` @94aa1a4 (blob 3cb3a73) y matriz CORE-014 (rama `microsoft-copilot/core-014-compat-review`, blob ba5f37b).
- ABI 1.1 `include/vcp/compat_abi.h` @3c9ecfe (blob 7489e6b): sitios `TICK`/`RESTART`, `epoch`, `sequence`, `generation`, códigos de resultado. Solo Win32 x86 (`#error` en otro caso), por eso el modelo **no la incluye**: replica códigos y campos.

## Qué es y qué no es
`prototypes/cooperative/` es un **modelo de la especificación** (máquina de estados pura), no un productor verificado. Los comportamientos de COMPAT-012 que modela:

| Cláusula COMPAT-012 | Modelo | Prueba |
|---|---|---|
| Manifiesto de admisión vacío, cerrado por defecto | `Manifest` vacío → `Rejected` | N1 |
| Autorización = instancia + perfil + generación + revisión | `Grant` exacto; cualquier campo distinto → `Rejected` | N3 |
| Cobertura completa de rutas (arranque, pausa, reinicio, cambio de partida, carga fallida) | `coverage != kAll` → `Rejected`, un bit faltante a la vez | N3 |
| Invalidar antes de reanudar; época nueva antes del tick; un solo reloj por llamada | `restart_notice` → `Rejected` hasta `world_usable`; evento `Restart` antes del `Tick` | P1, P2 |
| Segundo reinit en la misma transición no habilita | permanece inválido, una sola subida de época | P2 |
| Revocar: revisión antigua, productor duplicado, cambio de perfil/cadena, cambio anunciado | `observe`, `announce_chain_change`, segundo `link` | N5, N6 |
| Retirada: detener ya; sin ruta paralela mientras haya callbacks; autónomo tras baja confirmada; conservar marca de frame | estado `Draining` → `Autonomous` | P3 |
| Reconexión exige sesión nueva | misma generación → `Rejected` | P3, N6 |
| Sin reentrada ni hilo ajeno (ABI) | `Busy`, `WrongThread` | N4, N7 |
| Fallar cerrado antes de valores reservados (ABI) | `Capacity` | N8 |

Decisiones de modelado que **no** son texto de la especificación (revisar): el segundo `link` con productor activo lo revoca (interpretación de "revocar ante productor duplicado"); `tick` en `Draining` devuelve `Stale`; el evento `Restart` también se publica al inicio de sesión; `seed_for_test` es solo para agotamiento.

## Resultado
`g++ -std=c++17 -Wall -Wextra -Werror -pthread coop_producer_test.cpp`: **52 comprobaciones, 0 fallos**, también con `-fsanitize=address,undefined`. Solo Linux x64 con GCC; sin MSVC x86 ni CI.

## Bloqueo concreto para pasar de modelo a integración
Nada de esto levanta el bloqueo de COMPAT-012; el modelo no aporta evidencia nativa:
1. Titular operativo del dispatcher de Traffic: **sin designar** por el propietario.
2. Emisor del aviso primario de reinicio (titular cooperativo del sitio primario): **sin asignar**.
3. Canal privado de enlace Core↔publicador: **no existe** (la ABI 1.1 solo da descubrimiento y altas/bajas; no concede publicación de ticks).
4. Loader exacto, SHAs de módulos y traza nativa monotónica de `0x53E981`, `0x53C6DB`, `0x53C76D`: **sin evidencia**, requiere autorización aparte según el protocolo pre-GTA.

Siguiente paso posible (necesita decisión del propietario): designar titular y emisor; después, validar en host Win32 solo el camino binario nuevo y pedir auditoría independiente del SHA exacto. No se ha pedido ni hecho auditoría independiente de este modelo.
