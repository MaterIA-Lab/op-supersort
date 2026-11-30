"""Build and measure the registered Windows write-epoch sort screen."""

import argparse
import csv
import gzip
import importlib.util
import io
import json
import platform
import re
import statistics
import subprocess
import sys
from datetime import datetime, timezone
from itertools import product
from pathlib import Path


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SOURCE = HERE / "bench.cpp"
PREVIOUS = HERE.parent / "sparse-payload-stripes"
PROTOCOL = ROOT / "runs/2026-11-30-write-watch-payload/protocol.md"
sys.dont_write_bytecode = True
previous_spec = importlib.util.spec_from_file_location("sparse_payload", PREVIOUS / "run.py")
previous = importlib.util.module_from_spec(previous_spec)
previous_spec.loader.exec_module(previous)
SIZES = (131072, 524288)
PRIMARY = tuple((size, "sparse", seed) for size, seed in product(SIZES, (1813063, 1930919)))
HOLDOUT = tuple((size, "sparse", seed) for size, seed in product(SIZES, (2164903, 2280439)))
CASES = {"development": PRIMARY + ((524288, "clean", 2048951), (524288, "headers", 2048951)), "holdout": HOLDOUT}
METHODS = tuple(re.findall(r'EpochMethod\{"([^"]+)"', SOURCE.read_text(encoding="utf-8")))
CANDIDATES = tuple(name for name in METHODS if name.startswith("watch_pages_"))
LOGGED = tuple(name for name in METHODS if name.startswith("logged_pages_"))
REFERENCES = tuple(name for name in METHODS if not name.startswith(("logged_", "watch_")))
PHASES = ("arm_ns", "edit_ns", "query_ns", "inspect_ns", "sort_ns", "move_ns")
WARMUPS, ROUNDS = previous.WARMUPS, previous.ROUNDS


def build(work, highway):
    if previous.capture(["git", "-C", str(highway), "rev-parse", "HEAD"]).strip() != previous.HIGHWAY:
        raise ValueError("unexpected Highway revision")
    subprocess.run(["git", "-C", str(highway), "diff", "--quiet", "HEAD", "--", "hwy"], check=True)
    binary = work / "bench.exe"
    subprocess.run(["g++", *previous.FLAGS, "-isystem", str(highway), str(SOURCE),
                    str(highway / "hwy/abort.cc"), "-o", str(binary)], check=True)
    verification = previous.capture([str(binary), "--verify"])
    print(verification, end="", flush=True)
    (work / "verification.txt").write_text(verification, encoding="utf-8", newline="\n")
    return binary


def verify_case(rows, case):
    rounds = range(WARMUPS + ROUNDS)
    expected = set(product(METHODS, rounds))
    methods = {(row["method"], int(row["round"])) for row in rows}
    positions = {(int(row["round"]), int(row["order"])) for row in rows}
    if len(rows) != len(expected) or methods != expected or positions != set(product(rounds, range(len(METHODS)))):
        raise ValueError(f"incomplete or duplicated samples in {case}")
    for row in rows:
        times = [int(row[phase]) for phase in PHASES]
        dirty = int(row["dirty_pages"])
        tracker = row["method"].startswith(("watch_", "logged_", "protect_"))
        if ((int(row["rows"]), row["shape"], int(row["seed"])) != case or row["verified"] != "true"
                or min(times) < 0 or sum(times) != int(row["total_ns"]) or sum(times) <= 0
                or row["fallback"] not in ("0", "1") or (tracker and dirty < int(row["expected_pages"]))
                or not 0 <= int(row["selected_tail_lines"]) <= 3 * case[0]):
            raise ValueError(f"invalid sample in {case}")


def collect(work, binary, cases, cpu):
    rows = []
    for case in cases:
        size, shape, seed = case
        output = previous.capture([str(binary), str(size), shape, str(seed), str(cpu)])
        samples = list(csv.DictReader(io.StringIO(output)))
        verify_case(samples, case)
        rows.extend(samples)
        print(f"{size} {shape} {seed}: {len(samples)} verified calls", flush=True)
    output = io.StringIO(newline="")
    writer = csv.DictWriter(output, fieldnames=list(rows[0]), lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    (work / "raw.csv.gz").write_bytes(gzip.compress(output.getvalue().encode(), mtime=0))
    return len(rows)


def report(work):
    raw = work / "raw.csv.gz"
    metadata = json.loads((work / "metadata.json").read_text(encoding="utf-8"))
    if previous.sha256(raw) != metadata["raw_sha256"]:
        raise ValueError("archived samples differ from the recorded hash")
    with gzip.open(raw, "rt", encoding="utf-8", newline="") as stream:
        rows = list(csv.DictReader(stream))
    cases = CASES[metadata["phase"]]
    if len(rows) != metadata["verified_calls"] or len(rows) != len(cases) * len(METHODS) * (WARMUPS + ROUNDS):
        raise ValueError("unexpected number of samples")
    passed = dict.fromkeys(CANDIDATES, 0)
    print("rows,shape,seed,watch,watch_ms,reference,reference_ms,speedup,logged,logged_ms,logged_vs_watch,"
          "watched_full_ms,dirty_pages,expected_pages,tail_lines_pct,watch_arm_ms,watch_edit_ms,watch_query_ms,"
          "watch_inspect_ms,watch_sort_ms,watch_move_ms")
    for case in cases:
        case_rows = [r for r in rows if (int(r["rows"]), r["shape"], int(r["seed"])) == case]
        verify_case(case_rows, case)
        measured = {method: [r for r in case_rows if r["method"] == method and int(r["round"]) >= WARMUPS]
                    for method in METHODS}
        times = {method: statistics.median(int(row["total_ns"]) for row in group)
                 for method, group in measured.items()}
        watch, reference, logged = (min(group, key=times.__getitem__) for group in (CANDIDATES, REFERENCES, LOGGED))
        if case[1] == "sparse":
            for method in CANDIDATES:
                passed[method] += times[method] * 100 <= times[reference] * 77
        phases = [statistics.median(int(row[name]) for row in measured[watch]) / 1e6 for name in PHASES]
        row = measured[watch][0]
        selected = int(row["selected_tail_lines"]) / (case[0] * 3)
        print(f"{case[0]},{case[1]},{case[2]},{watch},{times[watch] / 1e6:.3f},"
              f"{reference},{times[reference] / 1e6:.3f},{times[reference] / times[watch]:.4f},"
              f"{logged},{times[logged] / 1e6:.3f},{times[logged] / times[watch]:.4f},"
              f"{times['watch_full_stream'] / 1e6:.3f},{row['dirty_pages']},{row['expected_pages']},{100 * selected:.3f},"
              + ",".join(f"{value:.3f}" for value in phases))
    print(f"Primary gate passes by fixed candidate: {passed}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    parser.add_argument("--highway", type=Path)
    parser.add_argument("--cpu", type=int, default=8)
    parser.add_argument("--phase", choices=CASES, default="development")
    parser.add_argument("--report-only", action="store_true")
    args = parser.parse_args()
    work = args.work.resolve()
    if args.report_only:
        report(work)
        return
    if platform.system() != "Windows" or args.highway is None:
        parser.error("measurement requires Windows and --highway")
    work.mkdir(parents=True, exist_ok=False)
    binary = build(work, args.highway.resolve())
    started = datetime.now(timezone.utc)
    count = collect(work, binary, CASES[args.phase], args.cpu)
    sources = (SOURCE, PROTOCOL, Path(__file__).resolve(), PREVIOUS / "bench.cpp", PREVIOUS / "run.py")
    metadata = {
        "phase": args.phase, "platform": platform.platform(), "cpu": previous.hardware(), "logical_cpu": args.cpu,
        "threads": 1, "page_bytes": 4096, "compiler": previous.capture(["g++", "--version"]).splitlines()[0],
        "flags": previous.FLAGS, "highway": previous.HIGHWAY, "started_utc": started.isoformat(),
        "finished_utc": datetime.now(timezone.utc).isoformat(), "warmups": WARMUPS, "measured_rounds": ROUNDS,
        "verified_calls": count, "source_sha256": {p.relative_to(ROOT).as_posix(): previous.sha256(p) for p in sources},
        "binary_sha256": previous.sha256(binary), "raw_sha256": previous.sha256(work / "raw.csv.gz"),
        "model": "gpt-6.2-sol", "tokens": "not captured", "session_cost": "not captured",
    }
    (work / "metadata.json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8", newline="\n")
    report(work)


if __name__ == "__main__":
    main()
