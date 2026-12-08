import json, hashlib, os, time
from dataclasses import dataclass, field, asdict
from typing import List, Dict, Any, Optional

@dataclass
class Checkpoint:
    task_id: str
    objective: str
    requirements: List[str] = field(default_factory=list)
    branch: str = ""
    commit: str = ""
    changes: List[str] = field(default_factory=list)
    tests: List[str] = field(default_factory=list)
    errors: List[str] = field(default_factory=list)
    decisions: List[str] = field(default_factory=list)
    pending: List[str] = field(default_factory=list)
    provider: str = ""
    created_at: float = field(default_factory=time.time)
    version: int = 1
    checksum: str = ""

    def compute_checksum(self) -> str:
        data = asdict(self)
        data.pop("checksum", None)
        raw = json.dumps(data, sort_keys=True, default=str)
        return hashlib.sha256(raw.encode()).hexdigest()

    def finalize(self):
        self.checksum = self.compute_checksum()

    def verify(self) -> bool:
        return self.checksum == self.compute_checksum()

    def to_dict(self) -> Dict[str, Any]:
        return asdict(self)

    @classmethod
    def from_dict(cls, d: Dict[str, Any]) -> "Checkpoint":
        return cls(**{k: v for k, v in d.items() if k in cls.__dataclass_fields__})
