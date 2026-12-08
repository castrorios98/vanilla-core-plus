COMPONENTS = [
    {"name": "json (stdlib)", "license": "PSF", "ok": True},
    {"name": "hashlib (stdlib)", "license": "PSF", "ok": True},
]
def evaluate():
    return [c for c in COMPONENTS if c["ok"]]
