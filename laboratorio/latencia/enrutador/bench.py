"""Reproducible synthetic route-only microbenchmark (no IPC, no LLM, no UI)."""
import csv
import json
import math
import platform
import random
import statistics
import time
from pathlib import Path
from router import Router, Target, Element, NS

N = 2000
SEED = 2726
TARGET = Target("app", "window", "focus")
ELEMENTS = tuple(Element(f"e{i}", f"Boton {i}", "button") for i in range(200))
COMMAND = 'clic en "Boton 137"'
ROOT = Path(__file__).parent

def percentile(xs,p):
    return sorted(xs)[math.ceil(len(xs)*p/100)-1]

def main():
    r = Router(TARGET)
    assert r.grant("bench", TARGET, 60*NS)
    def refresh():
        assert r.publish(TARGET, r.generation, time.monotonic_ns(), ELEMENTS)
    refresh()
    for i in range(100):
        if i % 25 == 0: refresh()
        assert r.route(f"pre{i}", "bench", TARGET, COMMAND).proposal
    trials = ["cold_index"] * N + ["warm_index"] * N
    random.Random(SEED).shuffle(trials)
    rows = []
    for i, mode in enumerate(trials):
        if i % 100 == 0: refresh()
        if mode == "cold_index":
            r.benchmark_drop_index()
        else:
            assert r.route(f"warm{i}", "bench", TARGET, COMMAND).proposal
        before = r.index_builds
        t0 = time.perf_counter_ns()
        out = r.route(f"test{i}", "bench", TARGET, COMMAND)
        dt = time.perf_counter_ns() - t0
        builds = r.index_builds - before
        assert builds == (1 if mode == "cold_index" else 0)
        assert out.proposal and not out.proposal.executable and out.proposal.element_id == "e137"
        rows.append((i, mode, dt, builds, out.proposal.element_id))
    with (ROOT/"raw.csv").open("w",newline="") as f:
        writer = csv.writer(f)
        writer.writerow(("sample","mode","wall_ns","index_builds","element_id"))
        writer.writerows(rows)
    result = {"python":platform.python_version(),"platform":platform.system(),
              "architecture":platform.machine(),"elements":len(ELEMENTS),
              "seed":SEED,"warmup":100,"trials_per_mode":N,
              "excludes":["startup", "IPC", "capture", "snapshot serialization/hash",
                          "provider events", "GPU", "LLM", "actual UI"],
              "mode":{}}
    for mode in ("cold_index","warm_index"):
        xs=[row[2] for row in rows if row[1]==mode]
        result["mode"][mode]={"n":len(xs), "p50_us":statistics.median(xs)/1000,
            "p95_us":percentile(xs,95)/1000,"p99_us":percentile(xs,99)/1000,
            "min_us":min(xs)/1000,"max_us":max(xs)/1000}
    (ROOT/"results.json").write_text(json.dumps(result,indent=2)+"\n")
    print(json.dumps(result,indent=2))

if __name__ == "__main__": main()

