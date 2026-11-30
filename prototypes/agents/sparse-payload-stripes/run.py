"""Build and run the registered sparse-payload sort screen."""

import argparse
import csv
import gzip
import hashlib
import io
import json
import os
import platform
import re
import statistics
import subprocess
from datetime import datetime, timezone
from itertools import product
from pathlib import Path


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SOURCE = HERE / "bench.cpp"
PROTOCOL = ROOT / "runs/2026-11-30-sparse-payload-stripes/protocol.md"
HIGHWAY = "a3f6f68fcc368e5e3025ca25805eabda9d8a456f"
FLAGS = "-O3 -march=znver3 -std=c++20 -DNDEBUG -Wall -Wextra -Wpedantic".split()
SIZES = 131072, 524288
DEVELOPMENT_SEEDS = 9256073, 9443833
HOLDOUT_SEEDS = 9631931, 9761297
PRIMARY = tuple((size, "sparse", seed) for size, seed in product(SIZES, DEVELOPMENT_SEEDS))
CONTROLS = ((524288, "constant", 9514603), (524288, "dense", 9514603))
HOLDOUT = tuple((size, "sparse", seed) for size, seed in product(SIZES, HOLDOUT_SEEDS))
CASES = {"development": PRIMARY + CONTROLS, "holdout": HOLDOUT}
WARMUPS, ROUNDS = 1, 5
METHODS = tuple(re.findall(r'Method\{"([^"]+)"', SOURCE.read_text(encoding="utf-8")))
CANDIDATES = tuple(method for method in METHODS if method.startswith("sparse_search_"))
REFERENCES = tuple(method for method in METHODS if method not in CANDIDATES)
SPARSE_REFERENCES = tuple(method for method in REFERENCES if method.startswith("sparse_"))
PACKAGE_REFERENCES = tuple(method for method in REFERENCES if not method.startswith("sparse_"))


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def capture(command):
    return subprocess.check_output(command, encoding="utf-8")


def hardware():
    if os.name == "nt":
        import winreg

        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                            r"HARDWARE\DESCRIPTION\System\CentralProcessor\0") as key:
            return winreg.QueryValueEx(key, "ProcessorNameString")[0].strip()
    for line in Path("/proc/cpuinfo").read_text(encoding="utf-8").splitlines():
        if line.startswith("model name"):
            return line.split(":", 1)[1].strip()
    raise RuntimeError("could not identify the processor")


def build(work, highway):
    if capture(["git", "-C", str(highway), "rev-parse", "HEAD"]).strip() != HIGHWAY:
        raise ValueError("unexpected Highway revision")
    subprocess.run(["git", "-C", str(highway), "diff", "--quiet", "HEAD", "--", "hwy"], check=True)
    binary = work / ("bench.exe" if os.name == "nt" else "bench")
    subprocess.run(["g++", *FLAGS, "-isystem", str(highway), str(SOURCE),
                    str(highway / "hwy/abort.cc"), "-o", str(binary)], check=True)
    verification = capture([str(binary), "--verify"])
    print(verification, end="", flush=True)
    (work / "verification.txt").write_text(verification, encoding="utf-8", newline="\n")
    return binary


def verify_case(rows, case):
    rounds = range(WARMUPS + ROUNDS)
    expected = set(product(METHODS, rounds))
    methods = {(row["method"], int(row["round"])) for row in rows}
    order = {(int(row["round"]), int(row["order"])) for row in rows}
    if len(rows) != len(expected) or methods != expected or order != set(product(rounds, range(len(METHODS)))):
        raise ValueError(f"incomplete or duplicated samples in {case}")
    for row in rows:
        times = [int(row[field]) for field in ("inspect_ns", "sort_ns", "move_ns")]
        if ((int(row["rows"]), row["shape"], int(row["seed"])) != case or row["verified"] != "true"
                or min(times) < 0 or sum(times) != int(row["total_ns"]) or sum(times) <= 0
                or row["fallback"] not in ("0", "1") or int(row["exceptions"]) < 0):
            raise ValueError(f"invalid sample in {case}")


def collect(work, binary, cases, cpu):
    rows = []
    for case in cases:
        size, shape, seed = case
        values = capture([str(binary), str(size), shape, str(seed), str(cpu)])
        samples = list(csv.DictReader(io.StringIO(values)))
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
    if sha256(raw) != metadata["raw_sha256"]:
        raise ValueError("archived samples differ from their recorded hash")
    with gzip.open(raw, "rt", encoding="utf-8", newline="") as stream:
        rows = list(csv.DictReader(stream))
    cases = CASES[metadata["phase"]]
    if len(rows) != metadata["verified_calls"] or len(rows) != len(cases) * len(METHODS) * (WARMUPS + ROUNDS):
        raise ValueError("unexpected number of samples")

    passed = dict.fromkeys(CANDIDATES, 0)
    print("rows,shape,seed,candidate,candidate_ms,reference,reference_ms,speedup,"
          "best_full_record_control,full_control_ms,candidate_vs_full,sparse_reference,sparse_vs_full,"
          "exceptions,used_fallback,tail_stores,inspection_ms,sort_ms,movement_ms,paired_wins")
    for case in cases:
        case_rows = [r for r in rows if (int(r["rows"]), r["shape"], int(r["seed"])) == case]
        verify_case(case_rows, case)
        measured = {method: [r for r in case_rows if r["method"] == method and int(r["round"]) >= WARMUPS]
                    for method in METHODS}
        medians = {method: statistics.median(int(r["total_ns"]) for r in values)
                   for method, values in measured.items()}
        candidate, reference, full, sparse_reference = (
            min(group, key=medians.__getitem__)
            for group in (CANDIDATES, REFERENCES, PACKAGE_REFERENCES, SPARSE_REFERENCES)
        )
        samples = measured[candidate]
        if case[1] == "sparse":
            for method in CANDIDATES:
                passed[method] += medians[method] * 100 <= medians[reference] * 77
        ref_by_round = {r["round"]: int(r["total_ns"]) for r in measured[reference]}
        wins = sum(int(r["total_ns"]) < ref_by_round[r["round"]] for r in samples)
        phase_ms = [statistics.median(int(r[field]) for r in samples) / 1e6
                    for field in ("inspect_ns", "sort_ns", "move_ns")]
        size, shape, seed = case
        print(f"{size},{shape},{seed},{candidate},{medians[candidate] / 1e6:.3f},{reference},"
              f"{medians[reference] / 1e6:.3f},{medians[reference] / medians[candidate]:.4f},"
              f"{full},{medians[full] / 1e6:.3f},{medians[full] / medians[candidate]:.4f},"
              f"{sparse_reference},{medians[full] / medians[sparse_reference]:.4f},"
              f"{samples[0]['exceptions']},{samples[0]['fallback']},{samples[0]['tail_stores']},"
              f"{phase_ms[0]:.3f},{phase_ms[1]:.3f},{phase_ms[2]:.3f},{wins}")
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
    if args.highway is None:
        parser.error("--highway is required for a benchmark run")
    work.mkdir(parents=True, exist_ok=False)
    binary = build(work, args.highway.resolve())
    started = datetime.now(timezone.utc)
    count = collect(work, binary, CASES[args.phase], args.cpu)
    metadata = {
        "phase": args.phase, "platform": platform.platform(), "cpu": hardware(), "logical_cpu": args.cpu,
        "threads": 1, "compiler": capture(["g++", "--version"]).splitlines()[0], "flags": FLAGS,
        "highway": HIGHWAY, "started_utc": started.isoformat(), "finished_utc": datetime.now(timezone.utc).isoformat(),
        "warmups": WARMUPS, "measured_rounds": ROUNDS, "verified_calls": count,
        "source_sha256": {str(path.relative_to(ROOT).as_posix()): sha256(path)
                          for path in (SOURCE, PROTOCOL, Path(__file__).resolve())},
        "binary_sha256": sha256(binary), "raw_sha256": sha256(work / "raw.csv.gz"),
        "model": "gpt-6.2-sol", "tokens": "not captured", "session_cost": "not captured",
    }
    (work / "metadata.json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8", newline="\n")
    report(work)


if __name__ == "__main__":
    main()
