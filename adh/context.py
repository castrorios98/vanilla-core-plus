from .checkpoint import Checkpoint

def compact_context(cp: Checkpoint, max_chars: int = 2000) -> str:
    lines = []
    lines.append(f"TASK:{cp.task_id}")
    lines.append(f"OBJ:{cp.objective}")
    if cp.requirements:
        lines.append("REQ:" + ";".join(cp.requirements))
    lines.append(f"BRANCH:{cp.branch} COMMIT:{cp.commit}")
    if cp.changes:
        lines.append("CHANGES:" + ";".join(cp.changes))
    if cp.tests:
        lines.append("TESTS:" + ";".join(cp.tests))
    if cp.errors:
        lines.append("ERRORS:" + ";".join(cp.errors))
    if cp.decisions:
        lines.append("DECISIONS:" + ";".join(cp.decisions))
    if cp.pending:
        lines.append("PENDING:" + ";".join(cp.pending))
    out = "\n".join(lines)
    if len(out) > max_chars:
        out = out[:max_chars] + "\n...[truncated]"
    return out
