import os, tempfile, sys
sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))
from adh.checkpoint import Checkpoint
from adh.store import CheckpointStore
from adh.context import compact_context
from adh.recovery import RecoveryManager
from adh.providers import SimulatedProvider
from adh.dedup import OperationDedup
from adh.metrics import measure_recovery

d = tempfile.mkdtemp()
store = CheckpointStore(os.path.join(d, "cp"))
cp = Checkpoint(task_id="demo", objective="implement feature X", requirements=["req1","req2"], branch="kilo/adh-003", commit="abc", pending=["step A","step B"])
cp.finalize()
store.save(cp)

providers = [SimulatedProvider("A", fail_after=0), SimulatedProvider("B", fail_after=0), SimulatedProvider("C")]
for p in providers:
    try:
        rm = RecoveryManager(store)
        (loaded, res), dt, ram = measure_recovery(lambda: rm.recover("demo", p))
        print(p.name, "->", res, "recovery_ms=%.2f ram=%.1fMB" % (dt, ram))
        break
    except Exception as e:
        print(p.name, "failed:", e)
