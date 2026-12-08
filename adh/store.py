import json, os, time, hashlib
from pathlib import Path
from .checkpoint import Checkpoint

class CheckpointStore:
    def __init__(self, root: str):
        self.root = Path(root)
        self.root.mkdir(parents=True, exist_ok=True)

    def _path(self, task_id: str) -> Path:
        return self.root / f"{task_id}.json"

    def save(self, cp: Checkpoint) -> str:
        cp.finalize()
        p = self._path(cp.task_id)
        tmp = p.with_suffix(".tmp")
        tmp.write_text(json.dumps(cp.to_dict(), indent=2), encoding="utf-8")
        os.replace(tmp, p)
        return str(p)

    def load(self, task_id: str) -> Checkpoint:
        p = self._path(task_id)
        raw = p.read_text(encoding="utf-8")
        try:
            data = json.loads(raw)
        except json.JSONDecodeError as e:
            raise ValueError("corrupt checkpoint: %s" % e)
        cp = Checkpoint.from_dict(data)
        if not cp.verify():
            raise ValueError("checkpoint checksum mismatch")
        return cp

    def exists(self, task_id: str) -> bool:
        return self._path(task_id).exists()

    def list_ids(self):
        return [p.stem for p in self.root.glob("*.json")]

    def mtime(self, task_id: str) -> float:
        return self._path(task_id).stat().st_mtime

    def external_modified(self, task_id: str, last_mtime: float) -> bool:
        try:
            return self.mtime(task_id) > last_mtime + 1e-6
        except FileNotFoundError:
            return True
