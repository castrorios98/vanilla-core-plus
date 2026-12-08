import subprocess, os
def ram_mb():
    try:
        pid = os.getpid()
        out = subprocess.check_output(["tasklist", "/FI", f"PID eq {pid}", "/FO", "CSV", "/NH"], text=True, stderr=subprocess.DEVNULL)
        # "name","pid","session","session#","mem usage"
        parts = out.strip().split(",")
        mem = parts[-1].replace('"','').replace(" K","").replace(",","").strip()
        return int(mem)/1024.0
    except Exception:
        return 0.0

import time
def measure_recovery(fn):
    t0 = time.perf_counter()
    r = fn()
    dt = (time.perf_counter()-t0)*1000
    return r, dt, ram_mb()
