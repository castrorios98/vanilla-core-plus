# Instrucciones obligatorias para agentes / Mandatory agent instructions

Aplica a todas las IA colaboradoras y toda tarea, incluida una auditoría breve.

1. Leer las instrucciones vigentes del proyecto y, si se tiene acceso, el protocolo y tareas del Hub de coordinación autorizado. Respetar la última decisión del propietario; preservar ramas estables y no fusionar sin revisión.
2. Trabajar en etapas pequeñas. Después de CADA hallazgo, avance significativo, decisión, corrección, prueba, error o bloqueo, publicar inmediatamente un checkpoint breve en la rama autorizada y actualizar el Hub con enlace/SHA, evidencia, estado y próximo paso, ANTES de seguir. No esperar al final de la tarea.
3. Verificar que el commit y el registro sean recuperables. Distinguir hechos comprobados, hipótesis y pruebas pendientes; no declarar pruebas que no se ejecutaron.
4. Si se aproxima un límite de contexto, tiempo o cuota, guardar primero el informe parcial. Si no hay acceso de escritura o falla, entregar de inmediato texto listo para guardar, ruta/rama, SHA base, estado y error exacto. No afirmar éxito ni prometer trabajo posterior.
5. Mantener documentación concisa, evitar duplicación y revisar rutinariamente estabilidad, rendimiento, compatibilidad y regresiones. No publicar información privada, secretos o recursos propietarios.

Estas reglas no implican ejecución autónoma ni acceso a herramientas no disponibles. Para agentes sin lectura automática de AGENTS.md, incluir estas instrucciones explícitamente en la asignación.

## Seguridad reforzada de Vanilla Core Plus
Obligatorio leer y cumplir [PROTOCOLO_VALIDACION_PRE_GTA.md](https://github.com/castrorios98/vanilla-core-plus/blob/main/docs/PROTOCOLO_VALIDACION_PRE_GTA.md) incluso en ramas que no lo contienen. Ningún ASI de Core se prueba en GTA hasta superar las puertas de integración, pruebas portables, host Windows x86, seguridad pertinente, auditoría independiente del candidato y autorización explícita del propietario. Primera prueba solo diagnóstico pasivo en copia respaldada; nunca parches activos como primera prueba. Registrar cada checkpoint de inmediato y bloquear si falta evidencia.
