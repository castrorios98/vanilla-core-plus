# CORE-016 · Contrato cooperativo privado Traffic/Core

## 1. Reserva y reconciliación

[Core #13](https://github.com/castrorios98/vanilla-core-plus/issues/13). Rama `codex/core-016-private-traffic-host` desde CORE-013 `8ffb8d52be6ebfb6568b23e6764eb74ef3d2766f`. COMPAT-012 `94aa1a4e30c802d83ee11385ec95e118bafc274f` es ancestro directo de esa línea. CORE-015 `d55fc6b6ed22b33a18b6558f8fbda171b3ee67c8` diverge de ella. Se incorporará su máquina cooperativa por cambios acotados, preservando el protocolo y los controles CORE-013, sin fusionar ramas.

COMPAT-012 separa producción, admisión, publicación, invalidación y retirada. La prueba nueva será un enlace binario Win32 x86 entre la vía de Traffic del host y un receptor DLL de Core, con ABI privada y manifiesto sintético. Se revisarán el segundo enlace, `Stale` y el evento inicial. Sin escribir hooks, aplicar modificaciones nativas, acceder a GTA, activar CLI ni compilar en esta etapa. El turno Win32 se tramitará por el Hub antes de la matriz.
