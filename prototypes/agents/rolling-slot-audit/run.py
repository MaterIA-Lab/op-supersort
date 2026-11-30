"""Audit frozen cyclic slots against age-tagged rolling argsort references."""

import argparse
import csv
import gzip
import hashlib
import io
import json
import os
import platform
import statistics
import struct
import subprocess
from datetime import datetime, timezone
from itertools import product
from pathlib import Path


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
PROTOCOL = ROOT / "runs/2026-11-30-rolling-slot-audit/protocol.md"
ORIGINAL = HERE.parent / "rolling-rank-chunks/bench.cpp"
VALIDATION = HERE.parent / "rolling-window-validation/bench.cpp"
SLOT_BENCH = HERE.parent / "rolling-slot-state/bench.cpp"
HEADER = ROOT / "prototypes/humans/rolling-slot-argsort/rolling_slot_argsort.hpp"
ARCHIVED = {
    ORIGINAL: "44e244ae4ac34ebc33bf55000644d22a19c261fb03bb7a2b31b0d18d249d4306",
    VALIDATION: "2d88413e69ef372638f936143c413d331fdb1e03333b0adc32a29128b2f6b3d3",
    SLOT_BENCH: "4fa6fe750b821dc270d0254c201f5ae06f9407dc377c0334e643c38f5340d3b0",
    HEADER: "76046db6e943ec4bc19b85843f007eec3f99e6ae79e36cf1f33c651c34d9b4f8",
}
HIGHWAY_COMMIT = "a3f6f68fcc368e5e3025ca25805eabda9d8a456f"
NYC_SHA = "897edda73c93d6457da063e32ec4653bcec7e67908fa76ed6d6fcad0f46c5807"
BTS_SHAS = {131135: "235076b1e830a871ab4fac2ee3302f28ef6bbe85fcf3bfe13c23a100a194cf87",
            262270: "3ab9a3e0e209c695cb85039395c457b4977750507a832d896e9ddcbac75f6780"}
TARGETS = {"native": ["-march=znver3"], "portable": ["-march=haswell", "-mclflushopt"]}
FLAGS = "-O3 -std=c++20 -DNDEBUG -Wall -Wextra -Wpedantic".split()
SEEDS, NYC_STARTS = (2946259, 3203059, 3583131, 3845549), (0, 16384)
CASES = (
    *((131072, "uniform", seed) for seed in SEEDS),
    *((131072, "keys16", seed) for seed in SEEDS[:2]),
    *((8192, "nyc_delay", start) for start in NYC_STARTS),
    *((131072, "bts_replay", start) for start in BTS_SHAS),
)
WARMUPS, ROUNDS = 2, 7
CANDIDATES = ("slots_frozen_stream", "slots_public_stream", "slots_public_cached")
AGE_REFERENCES = tuple(f"age_{placement}_{mode}" for placement, mode in product(("before", "after"), ("cached", "stream")))
OLD_REFERENCES = ("index_shift_cached", "index_shift_stream", "index_blend_cached", "index_blend_stream",
                  "window_vq", "rolling_stream", "union_pack")
REFERENCES = (*AGE_REFERENCES, *OLD_REFERENCES)
METHODS = (*CANDIDATES, *REFERENCES)


def digest(path):
    with path.open("rb") as handle:
        return hashlib.file_digest(handle, "sha256").hexdigest()


def capture(command):
    return subprocess.check_output(command, encoding="utf-8")


def write_json(path, content):
    with path.open("x", encoding="utf-8", newline="\n") as handle:
        json.dump(content, handle, indent=2)
        handle.write("\n")


def cpu_name():
    if os.name == "nt":
        import winreg

        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                            r"HARDWARE\DESCRIPTION\System\CentralProcessor\0") as key:
            return winreg.QueryValueEx(key, "ProcessorNameString")[0].strip()
    for line in Path("/proc/cpuinfo").read_text(encoding="utf-8").splitlines():
        if line.startswith("model name"):
            return line.split(":", 1)[1].strip()
    raise RuntimeError("CPU model missing")


def checked_sources(highway):
    if capture(["git", "-C", str(highway), "rev-parse", "HEAD"]).strip() != HIGHWAY_COMMIT:
        raise ValueError("unexpected Highway revision")
    subprocess.run(["git", "-C", str(highway), "diff", "--quiet", "HEAD", "--", "hwy"], check=True)
    for path, expected in ARCHIVED.items():
        if digest(path) != expected:
            raise ValueError(f"frozen source mismatch: {path}")
    sources = (PROTOCOL, HERE / "bench.cpp", Path(__file__).resolve(), *ARCHIVED)
    return {path.relative_to(ROOT).as_posix(): digest(path) for path in sources}


def source_slice(path, start, end):
    source = path.read_text(encoding="utf-8")
    first = source.index(start)
    return source[first:source.index(end, first)]


def build(work, highway, flags):
    reference = source_slice(ORIGINAL, "using Index = ", "template <std::size_t Width>\nvoid measure(")
    reference += source_slice(VALIDATION, "template <std::size_t Width>\nPositions index_positions",
                              "template <std::size_t Width>\nconstexpr std::array validation_methods")
    reference += source_slice(SLOT_BENCH, "constexpr std::size_t slots_per_vector", "struct Entry {")
    include = work / "audit-archived.inc"
    include.write_text(reference, encoding="utf-8", newline="\n")
    binary = work / ("bench.exe" if os.name == "nt" else "bench")
    subprocess.run(["g++", *flags, "-I", str(work), "-isystem", str(highway), str(HERE / "bench.cpp"),
                    str(highway / "hwy/abort.cc"), "-o", str(binary)], check=True)
    verification = capture([str(binary), "--verify"])
    print(verification, end="", flush=True)
    (work / "verification.txt").write_text(verification, encoding="utf-8", newline="\n")
    return binary, digest(include)


def prepare_data(work, nyc, bts):
    if digest(nyc) != NYC_SHA:
        raise ValueError("unexpected NYC flight export")
    with nyc.open(encoding="utf-8", newline="") as handle:
        flights = [(int(row["scheduled"]), int(row["id"]), int(row["actual"])) for row in csv.DictReader(handle)]
    flights.sort()
    inputs, hashes = {}, {}
    for start in NYC_STARTS:
        rows = flights[start:start + 8223]
        if len(rows) != 8223:
            raise ValueError("incomplete NYC delay segment")
        keys = [actual - scheduled + 32768 for scheduled, _, actual in rows]
        encoded = struct.pack(f"<{len(keys)}I", *keys)
        path = work / f"nyc-{start}.bin"
        path.write_bytes(encoded)
        inputs["nyc_delay", start] = path
        hashes[f"nyc-{start}"] = {"rows": len(rows), "distinct_keys": len(set(keys)), "sha256": digest(path)}
    for start, expected in BTS_SHAS.items():
        path = bts / f"flight_duration-{start}.bin"
        if digest(path) != expected:
            raise ValueError("unexpected BTS replay slice")
        inputs["bts_replay", start] = path
        hashes[f"bts-{start}"] = {"rows": 131103, "sha256": expected}
    write_json(work / "inputs.json", {"nyc_export_sha256": NYC_SHA, "segments": hashes})
    return inputs


def validate(rows, windows, shape, seed):
    expected = set(product(METHODS, range(WARMUPS + ROUNDS)))
    seen = {(row["method"], int(row["round"])) for row in rows}
    order = {(int(row["round"]), int(row["order"])) for row in rows}
    if (len(rows) != len(expected) or seen != expected
            or order != set(product(range(WARMUPS + ROUNDS), range(len(METHODS))))
            or any((int(row["windows"]), row["shape"], int(row["seed"])) != (windows, shape, seed)
                   or row["verified"] != "true" or int(row["total_ns"]) <= 0 for row in rows)):
        raise ValueError(f"incomplete or unverified case {windows} {shape} {seed}")


def collect(work, binary, inputs, cpu):
    header, all_rows = None, []
    for windows, shape, seed in CASES:
        args = [str(binary), str(windows), shape, str(seed), str(cpu)]
        if (shape, seed) in inputs:
            args.append(str(inputs[shape, seed]))
        reader = csv.DictReader(io.StringIO(capture(args)))
        rows = list(reader)
        if header is not None and reader.fieldnames != header:
            raise ValueError("CSV columns changed between cases")
        header = reader.fieldnames
        validate(rows, windows, shape, seed)
        all_rows.extend(rows)
        print(f"{windows} {shape} {seed}: {len(rows)} verified calls", flush=True)
    text = io.StringIO(newline="")
    writer = csv.DictWriter(text, fieldnames=header, lineterminator="\n")
    writer.writeheader()
    writer.writerows(all_rows)
    raw = work / "raw.csv.gz"
    with raw.open("xb") as handle:
        handle.write(gzip.compress(text.getvalue().encode(), mtime=0))
    return len(all_rows), digest(raw)


def report(work):
    raw = work / "raw.csv.gz"
    meta = json.loads((work / "metadata.json").read_text(encoding="utf-8"))
    if digest(raw) != meta["raw_sha256"] or digest(work.parent / "inputs.json") != meta["input_metadata_sha256"]:
        raise ValueError("evidence hash differs from the recorded value")
    with gzip.open(raw, "rt", encoding="utf-8", newline="") as handle:
        rows = list(csv.DictReader(handle))
    if len(rows) != len(CASES) * (WARMUPS + ROUNDS) * len(METHODS):
        raise ValueError("unexpected number of samples")
    passes = dict.fromkeys(CANDIDATES, 0)
    print(f"{meta['target']} medians")
    print("windows,shape,input,best_reference,ref_ms,best_slots,slots_ms,ratio,previous_ref,old_ms,old_ratio,"
          "public_ms,frozen_ms")
    for windows, shape, seed in CASES:
        samples = [row for row in rows if (int(row["windows"]), row["shape"], int(row["seed"])) == (windows, shape, seed)]
        validate(samples, windows, shape, seed)
        medians = {method: statistics.median(int(row["total_ns"]) for row in samples
                                            if row["method"] == method and int(row["round"]) >= WARMUPS)
                   for method in METHODS}
        best = min(REFERENCES, key=medians.__getitem__)
        old = min(OLD_REFERENCES, key=medians.__getitem__)
        candidate = min(CANDIDATES, key=medians.__getitem__)
        val = medians[candidate]
        print(f"{windows},{shape},{seed},{best},{medians[best] / 1e6:.3f},{candidate},{val / 1e6:.3f},"
              f"{medians[best] / val:.3f},{old},{medians[old] / 1e6:.3f},{medians[old] / val:.3f},"
              f"{medians['slots_public_stream'] / 1e6:.3f},{medians['slots_frozen_stream'] / 1e6:.3f}")
        if shape == "uniform":
            for name in CANDIDATES:
                passes[name] += medians[name] * 100 <= medians[best] * 77
    print(f"Primary passes by candidate: {passes}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    parser.add_argument("--highway", type=Path)
    parser.add_argument("--nyc", type=Path)
    parser.add_argument("--bts", type=Path)
    parser.add_argument("--cpu", type=int)
    parser.add_argument("--target", choices=TARGETS, action="append")
    parser.add_argument("--report-only", action="store_true")
    args = parser.parse_args()
    work = args.work.resolve()
    targets = args.target or TARGETS
    if args.report_only:
        for target in targets:
            report(work / target)
        return
    if args.highway is None or args.nyc is None or args.bts is None:
        parser.error("pass the pinned Highway checkout, NYC export and BTS slice directory")
    cpu = args.cpu if args.cpu is not None else (8 if os.name == "nt" else max(os.sched_getaffinity(0)))
    work.mkdir(parents=True, exist_ok=False)
    highway = args.highway.resolve()
    sources = checked_sources(highway)
    inputs = prepare_data(work, args.nyc.resolve(), args.bts.resolve())
    for target in targets:
        location = work / target
        location.mkdir()
        flags = [*FLAGS, *TARGETS[target]]
        binary, extracted = build(location, highway, flags)
        start = datetime.now(timezone.utc)
        calls, raw_sha = collect(location, binary, inputs, cpu)
        finish = datetime.now(timezone.utc)
        write_json(location / "metadata.json", {
            "target": target, "started_utc": start.isoformat(), "finished_utc": finish.isoformat(),
            "platform": platform.platform(), "cpu": cpu_name(), "logical_cpu": cpu, "threads": 1,
            "compiler": capture(["g++", "--version"]).splitlines()[0], "flags": flags, "highway_commit": HIGHWAY_COMMIT,
            "verified_calls": calls, "warmups": WARMUPS, "rounds": ROUNDS,
            "source_sha256": sources, "extracted_sha256": extracted, "input_metadata_sha256": digest(work / "inputs.json"),
            "binary_sha256": digest(binary), "raw_sha256": raw_sha,
            "model": "gpt-6.2-sol", "tokens": "not captured", "session_cost": "not captured", "external_compute_spend": 0,
        })
        report(location)


if __name__ == "__main__":
    main()
