from abc import ABC, abstractmethod

class Provider(ABC):
    name: str = ""
    @abstractmethod
    def run(self, prompt: str) -> str: ...

class SimulatedProvider(Provider):
    def __init__(self, name, credit_limit=100, fail_after=None):
        self.name = name
        self.credit_limit = credit_limit
        self.used = 0
        self.fail_after = fail_after
        self.calls = 0
    def run(self, prompt: str) -> str:
        self.calls += 1
        if self.fail_after is not None and self.calls > self.fail_after:
            raise RuntimeError(f"{self.name}: credits exhausted")
        cost = max(1, len(prompt)//100)
        if self.used + cost > self.credit_limit:
            raise RuntimeError(f"{self.name}: credits exhausted")
        self.used += cost
        return f"[{self.name}] done: {prompt[:40]}"
