from .store import CheckpointStore
from .context import compact_context
from .providers import Provider

class RecoveryManager:
    def __init__(self, store: CheckpointStore):
        self.store = store

    def recover(self, task_id: str, provider: Provider, last_mtime: float = None):
        cp = self.store.load(task_id)
        if last_mtime is not None and self.store.external_modified(task_id, last_mtime):
            raise RuntimeError("external modification detected")
        prompt = compact_context(cp)
        result = provider.run(prompt)
        return cp, result
