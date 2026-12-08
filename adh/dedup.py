import json, os
from pathlib import Path

class OperationDedup:
    def __init__(self, root: str):
        self.root = Path(root)
        self.root.mkdir(parents=True, exist_ok=True)
        self._file = self.root / "ops.json"
        self._data = json.loads(self._file.read_text()) if self._file.exists() else {}

    def seen(self, key: str) -> bool:
        return key in self._data

    def mark(self, key: str, result: str = "ok"):
        self._data[key] = result
        self._file.write_text(json.dumps(self._data))

    def guard(self, key: str, fn):
        if self.seen(key):
            return self._data[key]
        r = fn()
        self.mark(key, str(r))
        return r
