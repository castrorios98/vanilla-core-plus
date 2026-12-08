import os, tempfile, time, unittest
from adh.checkpoint import Checkpoint
from adh.store import CheckpointStore
from adh.dedup import OperationDedup
from adh.context import compact_context
from adh.recovery import RecoveryManager
from adh.providers import SimulatedProvider
from adh.secrets import redact
from adh.metrics import measure_recovery, ram_mb
import sys
sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))

class TestADH(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp()
        self.store = CheckpointStore(os.path.join(self.d, "cp"))
        self.dedup = OperationDedup(os.path.join(self.d, "ops"))

    def test_checkpoint_roundtrip(self):
        cp = Checkpoint(task_id="t1", objective="fix bug", requirements=["r1"], branch="b", commit="c1")
        cp.finalize()
        self.store.save(cp)
        loaded = self.store.load("t1")
        self.assertTrue(loaded.verify())
        self.assertEqual(loaded.objective, "fix bug")

    def test_checksum_tamper(self):
        cp = Checkpoint(task_id="t2", objective="x")
        cp.finalize()
        self.store.save(cp)
        # tamper
        p = os.path.join(self.d, "cp", "t2.json")
        import json
        data = json.load(open(p))
        data["objective"] = "hacked"
        json.dump(data, open(p, "w"))
        with self.assertRaises(ValueError):
            self.store.load("t2")

    def test_dedup(self):
        calls = []
        def fn():
            calls.append(1)
            return "result"
        r1 = self.dedup.guard("k", fn)
        r2 = self.dedup.guard("k", fn)
        self.assertEqual(len(calls), 1)
        self.assertEqual(r1, r2)

    def test_recovery_handoff(self):
        cp = Checkpoint(task_id="t3", objective="task", branch="b", commit="c", pending=["step2"])
        cp.finalize()
        self.store.save(cp)
        p1 = SimulatedProvider("p1", credit_limit=1000, fail_after=0)  # fails immediately
        p2 = SimulatedProvider("p2", credit_limit=1000)
        p3 = SimulatedProvider("p3", credit_limit=1000)
        # p1 fails
        with self.assertRaises(RuntimeError):
            p1.run(compact_context(cp))
        # recover with p2
        rm = RecoveryManager(self.store)
        loaded, res = rm.recover("t3", p2)
        self.assertIn("p2", res)
        # second recover with p3
        loaded2, res3 = rm.recover("t3", p3)
        self.assertIn("p3", res3)

    def test_external_modification(self):
        cp = Checkpoint(task_id="t4", objective="x")
        cp.finalize()
        self.store.save(cp)
        mt = self.store.mtime("t4")
        time.sleep(0.05)
        # touch file
        p = os.path.join(self.d, "cp", "t4.json")
        os.utime(p, None)
        rm = RecoveryManager(self.store)
        with self.assertRaises(RuntimeError):
            rm.recover("t4", SimulatedProvider("p", credit_limit=10), last_mtime=mt)

    def test_secrets_redact(self):
        t = "api_key=SECRET123 password: abc"
        r = redact(t)
        self.assertNotIn("SECRET123", r)

    def test_metrics(self):
        def f():
            time.sleep(0.01)
            return "ok"
        r, dt, ram = measure_recovery(f)
        self.assertEqual(r, "ok")
        self.assertGreater(dt, 0)
        self.assertGreaterEqual(ram, 0)

    def test_compact_size(self):
        cp = Checkpoint(task_id="t5", objective="o", requirements=["r"]*5, changes=["c"]*5, pending=["p"]*5)
        ctx = compact_context(cp, max_chars=300)
        self.assertLessEqual(len(ctx), 320)

if __name__ == "__main__":
    unittest.main()

    def test_corrupt_checkpoint(self):
        cp = Checkpoint(task_id="cx", objective="x")
        cp.finalize()
        self.store.save(cp)
        p = os.path.join(self.d, "cp", "cx.json")
        open(p, "w").write("{broken")
        with self.assertRaises(ValueError):
            self.store.load("cx")

    def test_dpapi_roundtrip(self):
        from adh.secrets import dpapi_protect, dpapi_unprotect
        data = b"api_key=SECRET"
        enc = dpapi_protect(data)
        self.assertNotEqual(enc, data)
        self.assertEqual(dpapi_unprotect(enc), data)

    def test_context_preserves_requirements(self):
        cp = Checkpoint(task_id="ctx", objective="o", requirements=["r1","r2"])
        ctx = compact_context(cp)
        self.assertIn("r1", ctx)
        self.assertIn("r2", ctx)

class TestADH2(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp()
        self.store = CheckpointStore(os.path.join(self.d, "cp"))

    def test_corrupt_checkpoint(self):
        cp = Checkpoint(task_id="cx", objective="x")
        cp.finalize()
        self.store.save(cp)
        p = os.path.join(self.d, "cp", "cx.json")
        open(p, "w").write("{broken")
        with self.assertRaises(ValueError):
            self.store.load("cx")

    def test_dpapi_roundtrip(self):
        from adh.secrets import dpapi_protect, dpapi_unprotect
        data = b"api_key=SECRET"
        enc = dpapi_protect(data)
        self.assertNotEqual(enc, data)
        self.assertEqual(dpapi_unprotect(enc), data)

    def test_context_preserves_requirements(self):
        cp = Checkpoint(task_id="ctx", objective="o", requirements=["r1","r2"])
        from adh.context import compact_context
        ctx = compact_context(cp)
        self.assertIn("r1", ctx)
        self.assertIn("r2", ctx)
