"""Measure and verify full rolling argsort with an index consumer."""

import argparse
import csv
import gzip
import hashlib
import io
import json
import os
import platform
import statistics
import subprocess
from datetime import datetime, timezone
from itertools import product
from pathlib import Path


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
PROTOCOL = ROOT / "runs/2026-11-29-rolling-output-consumer/protocol.md"
ARCHIVED_REFERENCE = HERE.parent / "rolling-window-validation/bench.cpp"
PUBLIC_HEADER = ROOT / "prototypes/humans/rolling-slot-argsort/rolling_slot_argsort.hpp"
ARCHIVED = {
    ARCHIVED_REFERENCE: "2d88413e69ef372638f936143c413d331fdb1e03333b0adc32a29128b2f6b3d3",
    PUBLIC_HEADER: "76046db6e943ec4bc19b85843f007eec3f99e6ae79e36cf1f33c651c34d9b4f8",
}
FLIGHT_HASHES = {
    131135: "235076b1e830a871ab4fac2ee3302f28ef6bbe85fcf3bfe13c23a100a194cf87",
    262270: "3ab9a3e0e209c695cb85039395c457b4977750507a832d896e9ddcbac75f6780",
}
FLAGS = "-O3 -march=haswell -mclflushopt -std=c++20 -DNDEBUG -Wall -Wextra -Wpedantic".split()
SEEDS, WINDOW_COUNTS = (2110247, 2287219), (1024, 131072, 524288)
SYNTHETIC = tuple((n, "uniform", seed) for n, seed in product(WINDOW_COUNTS, SEEDS))
FLIGHTS = tuple((131072, "flight_duration", start) for start in FLIGHT_HASHES)
STORES = ("cached", "stream")
COMPARISONS = ("sort", "scan", "fused")
METHODS = tuple(f"{task}_{method}_{store}"
                for task, method, store in product(COMPARISONS, ("slots", "blend"), STORES))
WARMUPS, ROUNDS = 2, 7


def digest(path):
    with path.open("rb") as handle:
        return hashlib.file_digest(handle, "sha256").hexdigest()


def capture(command):
    return subprocess.check_output(command, encoding="utf-8")


def hardware():
    if os.name == "nt":
        import winreg

        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                            r"HARDWARE\DESCRIPTION\System\CentralProcessor\0") as key:
            model = winreg.QueryValueEx(key, "ProcessorNameString")[0].strip()
        return {"cpu": model, "logical_processors": os.cpu_count()}
    relevant = {"Model name", "L1d cache", "L2 cache", "L3 cache", "Hypervisor vendor", "CPU(s)"}
    fields = json.loads(capture(["lscpu", "--json"]))["lscpu"]
    return {row["field"].rstrip(":"): row["data"] for row in fields if row["field"].rstrip(":") in relevant}


def build(work):
    for path, expected in ARCHIVED.items():
        if digest(path) != expected:
            raise ValueError(f"archived source hash changed: {path.name}")
    source = ARCHIVED_REFERENCE.read_text(encoding="utf-8")
    start = source.index("template <std::size_t Width>\nPositions index_positions")
    end = source.index("template <std::size_t Width>\nconstexpr std::array validation_methods")
    extracted = work / "index-reference.inc"
    extracted.write_text(source[start:end], encoding="utf-8", newline="\n")
    binary = work / ("bench.exe" if os.name == "nt" else "bench")
    subprocess.run(["g++", *FLAGS, "-I", str(work), str(HERE / "bench.cpp"), "-o", str(binary)], check=True)
    verification = capture([str(binary), "--verify"])
    print(verification, end="", flush=True)
    (work / "verification.txt").write_text(verification, encoding="utf-8", newline="\n")
    return binary, digest(extracted)


def validate_case(rows, windows, shape, seed):
    expected = set(product(METHODS, range(WARMUPS + ROUNDS)))
    observed = {(row["method"], int(row["round"])) for row in rows}
    shuffle = {(int(row["round"]), int(row["order"])) for row in rows}
    if (len(rows) != len(expected) or observed != expected
            or shuffle != set(product(range(WARMUPS + ROUNDS), range(len(METHODS))))
            or any((int(row["windows"]), row["shape"], int(row["seed"])) != (windows, shape, seed)
                   or row["verified"] != "true" or int(row["total_ns"]) <= 0 for row in rows)):
        raise ValueError(f"incomplete or unverified case {windows} {shape} {seed}")


def collect(work, binary, cases, cpu, flights):
    header, samples = None, []
    for windows, shape, seed in cases:
        command = [str(binary), str(windows), str(seed), str(cpu)]
        if shape == "flight_duration":
            command.append(str(flights[seed]))
        reader = csv.DictReader(io.StringIO(capture(command)))
        rows = list(reader)
        if header is not None and header != reader.fieldnames:
            raise ValueError("CSV columns changed between cases")
        header = reader.fieldnames
        validate_case(rows, windows, shape, seed)
        samples.extend(rows)
        print(f"{windows} {shape} {seed}: {len(rows)} verified calls", flush=True)
    output = io.StringIO(newline="")
    writer = csv.DictWriter(output, fieldnames=header, lineterminator="\n")
    writer.writeheader()
    writer.writerows(samples)
    raw = work / "raw.csv.gz"
    with raw.open("xb") as handle:
        handle.write(gzip.compress(output.getvalue().encode(), mtime=0))
    return len(samples), digest(raw)


def report(work):
    raw = work / "raw.csv.gz"
    metadata = json.loads((work / "metadata.json").read_text(encoding="utf-8"))
    if digest(raw) != metadata["raw_sha256"]:
        raise ValueError("raw sample digest differs from the recorded value")
    with gzip.open(raw, "rt", encoding="utf-8", newline="") as handle:
        rows = list(csv.DictReader(handle))
    cases = SYNTHETIC + (FLIGHTS if metadata["with_flights"] else ())
    if len(rows) != len(cases) * len(METHODS) * (WARMUPS + ROUNDS):
        raise ValueError("unexpected number of samples")
    passed = {task: dict.fromkeys(STORES, 0) for task in COMPARISONS}
    print("windows,shape,input,comparison,best_reference,reference_ms,best_slots,slots_ms,speedup")
    for windows, shape, seed in cases:
        samples = [row for row in rows if (int(row["windows"]), row["shape"], int(row["seed"])) == (windows, shape, seed)]
        validate_case(samples, windows, shape, seed)
        medians = {method: statistics.median(int(row["total_ns"]) for row in samples
                                            if row["method"] == method and int(row["round"]) >= WARMUPS)
                   for method in METHODS}
        for task in COMPARISONS:
            reference_groups = ("scan", "fused") if task == "fused" else (task,)
            reference = min((f"{group}_blend_{store}" for group, store in product(reference_groups, STORES)),
                            key=medians.__getitem__)
            candidate = min((f"{task}_slots_{store}" for store in STORES), key=medians.__getitem__)
            ref_ns, candidate_ns = medians[reference], medians[candidate]
            print(f"{windows},{shape},{seed},{task},{reference},{ref_ns / 1e6:.3f},"
                  f"{candidate},{candidate_ns / 1e6:.3f},{ref_ns / candidate_ns:.3f}")
            if windows == 131072 and shape == "uniform":
                for store in STORES:
                    passed[task][store] += medians[f"{task}_slots_{store}"] * 100 <= ref_ns * 77
    print(f"Primary passes by candidate store: {passed}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    parser.add_argument("--cpu", type=int)
    parser.add_argument("--flights", type=Path)
    parser.add_argument("--report-only", action="store_true")
    args = parser.parse_args()
    work = args.work.resolve()
    if args.report_only:
        report(work)
        return
    cpu = args.cpu if args.cpu is not None else (8 if os.name == "nt" else max(os.sched_getaffinity(0)))
    flights = {}
    if args.flights:
        for start, expected in FLIGHT_HASHES.items():
            path = args.flights.resolve() / f"flight_duration-{start}.bin"
            if digest(path) != expected:
                raise ValueError(f"unexpected archived flight slice: {start}")
            flights[start] = path
    work.mkdir(parents=True, exist_ok=False)
    binary, extracted = build(work)
    started = datetime.now(timezone.utc)
    count, raw_sha = collect(work, binary, SYNTHETIC + (FLIGHTS if flights else ()), cpu, flights)
    finished = datetime.now(timezone.utc)
    sources = (PROTOCOL, ARCHIVED_REFERENCE, PUBLIC_HEADER, HERE / "bench.cpp", Path(__file__).resolve())
    data = {
        "started_utc": started.isoformat(), "finished_utc": finished.isoformat(),
        "platform": platform.platform(), "hardware": hardware(), "logical_cpu": cpu, "threads": 1,
        "compiler": capture(["g++", "--version"]).splitlines()[0], "flags": FLAGS,
        "with_flights": bool(flights), "flight_hashes": FLIGHT_HASHES if flights else {},
        "warmups": WARMUPS, "measured_rounds": ROUNDS, "verified_calls": count,
        "source_sha256": {path.relative_to(ROOT).as_posix(): digest(path) for path in sources},
        "extracted_reference_sha256": extracted, "binary_sha256": digest(binary), "raw_sha256": raw_sha,
        "model": "gpt-6.2-sol", "tokens": "not captured", "session_cost": "not captured",
    }
    with (work / "metadata.json").open("x", encoding="utf-8", newline="\n") as handle:
        json.dump(data, handle, indent=2)
        handle.write("\n")
    report(work)


if __name__ == "__main__":
    main()
