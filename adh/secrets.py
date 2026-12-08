import re
SECRET_PATTERNS = [re.compile(r"(?i)(api[_-]?key|token|password|secret)\s*[:=]\s*\S+")]
def redact(text: str) -> str:
    out = text
    for p in SECRET_PATTERNS:
        out = p.sub(lambda m: m.group(0).split(m.group(0)[-1])[0] + "***", out)
    return out
