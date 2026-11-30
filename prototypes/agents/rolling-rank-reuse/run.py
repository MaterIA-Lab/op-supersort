"""Build and report the registered test of live rolling inversion counts."""

import argparse
import csv
import gzip
import importlib.util
import io
import json
import os
import platform
import statistics
import subprocess
import sys
from array import array
from datetime import datetime, timezone
from itertools import product
from pathlib import Path


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
ARCHIVE_DIR = HERE.parent / "rolling-slot-audit"
PROTOCOL = ROOT / "runs/2026-11-30-rolling-rank-reuse/protocol.md"
PRIMARY = tuple((131072, "uniform", seed) for seed in (7118291, 7346047, 7595833, 7821491))
CONTROLS = ((131072, "keys16", 8139203), (131072, "keys16", 8433721),
            (1024, "uniform", 8719019), (524288, "uniform", 9037211))
STORE_MODES = ("cached", "stream")
CANDIDATES = tuple(f"reuse_{layout}_{mode}" for layout, mode in product(("vector", "split"), STORE_MODES))
PAIRED = tuple(f"age_paired_{mode}" for mode in STORE_MODES)
PACKED = tuple(f"age_packed_{mode}" for mode in STORE_MODES)
REPLAY = tuple(f"replay_{mode}" for mode in STORE_MODES)
sys.dont_write_bytecode = True
archive_spec = importlib.util.spec_from_file_location("rolling_slot_audit", ARCHIVE_DIR / "run.py")
archive = importlib.util.module_from_spec(archive_spec)
archive_spec.loader.exec_module(archive)
FLIGHTS = tuple((131072, "bts_replay", start) for start in archive.BTS_SHAS)
REFERENCES = (*archive.METHODS, *PAIRED, *PACKED)
METHODS = (*REFERENCES, *CANDIDATES, *REPLAY)


def extend_harness():
    source = (ARCHIVE_DIR / "bench.cpp").read_text(encoding="utf-8")
    first = source.index("template <bool Before>\nvoid update_ages")
    motion = source.index("    const auto first = ", first)
    end = source.index("template <bool Stream>\nvoid emit_ages", motion)
    # Factor out the original byte movement so every rank source uses it.
    move = "template <bool Before>\nvoid move_ages(__m256i& order, unsigned expired, unsigned incoming) {\n"
    lookup = source[first:motion] + "    move_ages<Before>(order, expired, incoming);\n}\n\n"
    source = source[:first] + move + source[motion:end] + lookup + source[end:]
    oracle_line = "const auto expected = stable_oracle<width>(keys, windows);"
    ranks_line = "const auto ranks = prepare_ranks(expected);"
    edits = (
        ("void verify_audit() {", '#include "kernels.inc"\n\nvoid verify_audit() {', 1),
        ("for (const auto method : audit_methods)", "for (const auto method : trial_methods)", 1),
        ("auto order = audit_methods;", "auto order = trial_methods;", 1),
        *((f"\n{indent}{oracle_line}", f"\n{indent}{oracle_line}\n{indent}{ranks_line}", 1)
          for indent in ("    ", "            ")),
        ("method.run(keys.data(), windows, output.get());",
         "method.run(keys.data(), windows, output.get(), ranks.data());", 2),
        ("_mm_mfence();", "flush_lines(ranks.data(), ranks.size() * sizeof(RankPair));\n            _mm_mfence();", 1),
    )
    for before, after, count in edits:
        if source.count(before) != count:
            raise ValueError(f"archived harness seam changed: {before}")
        source = source.replace(before, after)
    return "#include <utility>\n" + source


def build(work, highway, target):
    for name, expected in {
        "bench.cpp": "6a4bc8f64689afe0c68960e1d55ebd6d424a518b91c8dd40ec5b5913a5a45ade",
        "run.py": "eaa1b33b1678a3417293d3f2fb5577cb44185241da56e00b2ab9f514d35ecbf9",
    }.items():
        if archive.digest(ARCHIVE_DIR / name) != expected:
            raise ValueError(f"archived index audit changed: {name}")
    sources = archive.checked_sources(highway)
    for path in (PROTOCOL, HERE / "kernels.inc", Path(__file__).resolve()):
        sources[path.relative_to(ROOT).as_posix()] = archive.digest(path)
    reference = archive.source_slice(archive.ORIGINAL, "using Index = ", "template <std::size_t Width>\nvoid measure(")
    reference += archive.source_slice(archive.VALIDATION, "template <std::size_t Width>\nPositions index_positions",
                                      "template <std::size_t Width>\nconstexpr std::array validation_methods")
    reference += archive.source_slice(archive.SLOT_BENCH, "constexpr std::size_t slots_per_vector", "struct Entry {")
    include = work / "audit-archived.inc"
    include.write_text(reference, encoding="utf-8", newline="\n")
    harness = work / "rank-reuse.cpp"
    harness.write_text(extend_harness(), encoding="utf-8", newline="\n")
    flags = [*archive.FLAGS, *archive.TARGETS[target]]
    binary = work / ("bench.exe" if os.name == "nt" else "bench")
    subprocess.run(["g++", *flags, "-I", str(HERE), "-I", str(work), "-isystem", str(highway),
                    str(harness), str(highway / "hwy/abort.cc"), "-o", str(binary)], check=True)
    verification = archive.capture([str(binary), "--verify"])
    print(verification, end="", flush=True)
    (work / "verification.txt").write_text(verification, encoding="utf-8", newline="\n")
    metadata = {
        "target": target, "flags": flags, "compiler": archive.capture(["g++", "--version"]).splitlines()[0],
        "highway": archive.HIGHWAY_COMMIT, "source_sha256": sources,
        "generated_source_sha256": {path.name: archive.digest(path) for path in (harness, include)},
        "binary_sha256": archive.digest(binary),
    }
    return binary, metadata


def synthetic_keys(count, seed, key_mask):
    mask = (1 << 64) - 1
    for _ in range(count):
        seed = (seed + 0x9e3779b97f4a7c15) & mask
        value = ((seed ^ (seed >> 30)) * 0xbf58476d1ce4e5b9) & mask
        value = ((value ^ (value >> 27)) * 0x94d049bb133111eb) & mask
        yield (value ^ (value >> 31)) & key_mask


def prepare_inputs(work, flights):
    paths = {}
    for case in PRIMARY + CONTROLS + (FLIGHTS if flights else ()):
        windows, shape, seed = case
        if shape == "bts_replay":
            path = flights.resolve() / f"flight_duration-{seed}.bin"
            if archive.digest(path) != archive.BTS_SHAS[seed]:
                raise ValueError(f"unexpected BTS input: {seed}")
        else:
            path = work / f"{shape}-{seed}.bin"
            keys = array("I", synthetic_keys(windows + 31, seed, 15 if shape == "keys16" else 0xffffffff))
            if sys.byteorder != "little":
                keys.byteswap()
            path.write_bytes(keys.tobytes())
        if path.stat().st_size != (windows + 31) * 4:
            raise ValueError(f"wrong input length: {path}")
        paths[case] = path
    return paths


def verify_case(samples, case):
    rounds = range(archive.WARMUPS + archive.ROUNDS)
    expected = set(product(METHODS, rounds))
    observed = {(row["method"], int(row["round"])) for row in samples}
    positions = {(int(row["round"]), int(row["order"])) for row in samples}
    if (len(samples) != len(expected) or observed != expected
            or positions != set(product(rounds, range(len(METHODS))))
            or any((int(row["windows"]), row["shape"], int(row["seed"])) != case
                   or row["verified"] != "true" or int(row["total_ns"]) <= 0 for row in samples)):
        raise ValueError(f"incomplete or unverified case {case}")


def collect(work, binary, inputs, cpu):
    rows = []
    for case, path in inputs.items():
        windows, shape, seed = case
        text = archive.capture([str(binary), str(windows), shape, str(seed), str(cpu), str(path)])
        samples = list(csv.DictReader(io.StringIO(text)))
        verify_case(samples, case)
        rows.extend(samples)
        print(f"{windows} {shape} {seed}: {len(samples)} verified calls", flush=True)
    output = io.StringIO(newline="")
    writer = csv.DictWriter(output, fieldnames=list(rows[0]), lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    (work / "raw.csv.gz").write_bytes(gzip.compress(output.getvalue().encode(), mtime=0))
    return len(rows)


def report(work):
    metadata = json.loads((work / "metadata.json").read_text(encoding="utf-8"))
    raw = work / "raw.csv.gz"
    if archive.digest(raw) != metadata["raw_sha256"]:
        raise ValueError("raw digest differs from metadata")
    with gzip.open(raw, "rt", encoding="utf-8", newline="") as handle:
        rows = list(csv.DictReader(handle))
    cases = PRIMARY + CONTROLS + (FLIGHTS if metadata["with_flights"] else ())
    if len(rows) != metadata["verified_calls"] or len(rows) != len(cases) * len(METHODS) * (archive.WARMUPS + archive.ROUNDS):
        raise ValueError("unexpected number of samples")
    passed = dict.fromkeys(CANDIDATES, 0)
    print("windows,shape,input,best_reference,reference_ms,best_reuse,reuse_ms,reuse_speedup,"
          "matched_packed_speedup,paired_speedup,best_replay,replay_ms,replay_speedup,reuse_round_wins")
    for case in cases:
        samples = [row for row in rows if (int(row["windows"]), row["shape"], int(row["seed"])) == case]
        verify_case(samples, case)
        times = {(row["method"], int(row["round"])): int(row["total_ns"]) for row in samples}
        measured = range(archive.WARMUPS, archive.WARMUPS + archive.ROUNDS)
        medians = {method: statistics.median(times[method, r] for r in measured) for method in METHODS}
        reference, reuse, paired, replay = (min(group, key=medians.__getitem__)
                                           for group in (REFERENCES, CANDIDATES, PAIRED, REPLAY))
        ref_ns, reuse_ns = medians[reference], medians[reuse]
        matched = f"age_packed_{reuse.rsplit('_', maxsplit=1)[-1]}"
        wins = sum(times[reuse, r] < times[reference, r] for r in measured)
        print(f"{case[0]},{case[1]},{case[2]},{reference},{ref_ns / 1e6:.4f},"
              f"{reuse},{reuse_ns / 1e6:.4f},{ref_ns / reuse_ns:.4f},{medians[matched] / reuse_ns:.4f},"
              f"{ref_ns / medians[paired]:.4f},{replay},{medians[replay] / 1e6:.4f},"
              f"{ref_ns / medians[replay]:.4f},{wins}")
        if case in PRIMARY:
            for candidate in CANDIDATES:
                passed[candidate] += medians[candidate] * 100 <= ref_ns * 77
    print(f"Primary gate passes by fixed candidate: {passed}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    parser.add_argument("--highway", type=Path)
    parser.add_argument("--flights", type=Path)
    parser.add_argument("--cpu", type=int, default=8)
    parser.add_argument("--target", choices=archive.TARGETS, default="native")
    parser.add_argument("--report-only", action="store_true")
    args = parser.parse_args()
    work = args.work.resolve()
    if args.report_only:
        report(work)
        return
    if args.highway is None:
        parser.error("--highway is required for a benchmark run")
    work.mkdir(parents=True, exist_ok=False)
    binary, metadata = build(work, args.highway.resolve(), args.target)
    inputs = prepare_inputs(work, args.flights)
    started = datetime.now(timezone.utc)
    verified_calls = collect(work, binary, inputs, args.cpu)
    metadata.update({
        "started_utc": started.isoformat(), "finished_utc": datetime.now(timezone.utc).isoformat(),
        "platform": platform.platform(), "cpu": archive.cpu_name(), "logical_cpu": args.cpu, "threads": 1,
        "warmups": archive.WARMUPS, "measured_rounds": archive.ROUNDS, "verified_calls": verified_calls,
        "with_flights": args.flights is not None, "raw_sha256": archive.digest(work / "raw.csv.gz"),
        "inputs": [{"windows": n, "shape": shape, "input": seed, "sha256": archive.digest(path)}
                   for (n, shape, seed), path in inputs.items()],
        "model": "gpt-6.2-sol", "tokens": "not captured", "session_cost": "not captured",
    })
    archive.write_json(work / "metadata.json", metadata)
    report(work)


if __name__ == "__main__":
    main()
