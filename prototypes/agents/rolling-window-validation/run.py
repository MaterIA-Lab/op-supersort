"""Build, run and summarize the registered rolling argsort validation."""

import argparse
import bisect
import csv
import gzip
import hashlib
import io
import json
import platform
import statistics
import struct
import subprocess
from datetime import datetime, timezone
from itertools import product
from operator import itemgetter
from pathlib import Path


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
PROTOCOL = ROOT / "runs/2026-11-29-rolling-window-validation/protocol.md"
ARCHIVE = HERE.parent / "rolling-rank-chunks/bench.cpp"
ARCHIVE_SHA = "44e244ae4ac34ebc33bf55000644d22a19c261fb03bb7a2b31b0d18d249d4306"
OBSERVATIONS_SHA = "bc5c4b324ced2fd550201ce9aad931a3e3f1cb83b2c07d2cc52154d7f7404c29"
HIGHWAY_COMMIT = "a3f6f68fcc368e5e3025ca25805eabda9d8a456f"
FLAGS = "-O3 -march=znver3 -std=c++20 -DNDEBUG -Wall -Wextra -Wpedantic".split()
WIDTHS = (32, 64)
WINDOWS, WARMUPS, ROUNDS = 131072, 2, 7
SEEDS, SEGMENT_STARTS = (273289, 417841), (0, 393405)
SYNTHETIC_SHAPES, REAL_SHAPES = ("uniform", "keys16"), ("flight_duration", "duration_diff")
FROZEN_REFERENCES = ("window_vq", "rolling_binary", "rolling_simd", "rolling_stream", "rolling_direct", "union_walk")
NEW_REFERENCES = ("index_shift_cached", "index_shift_stream", "index_blend_cached", "index_blend_stream")
REFERENCES = (*FROZEN_REFERENCES, *NEW_REFERENCES)
CANDIDATE = "union_pack"
METHODS = (*REFERENCES, CANDIDATE)
CASES = tuple((width, shape, seed) for width in WIDTHS for shapes, seeds in
              ((SYNTHETIC_SHAPES, SEEDS), (REAL_SHAPES, SEGMENT_STARTS)) for shape, seed in product(shapes, seeds))


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def capture(command):
    return subprocess.check_output(command, encoding="utf-8")


def write_json(path, data):
    with path.open("x", encoding="utf-8", newline="\n") as handle:
        json.dump(data, handle, indent=2)
        handle.write("\n")


def host_name():
    import winreg

    with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                        r"HARDWARE\DESCRIPTION\System\CentralProcessor\0") as key:
        return winreg.QueryValueEx(key, "ProcessorNameString")[0].strip()


def key_path(work, shape, start):
    return work / f"{shape}-{start}.bin"


def rank_geometry(series, width):
    keys = series[:WINDOWS + width - 1]
    order = sorted((key, slot) for slot, key in enumerate(keys[:width]))
    displacement = []
    for incoming in range(width, len(keys)):
        expired = incoming - width
        old = bisect.bisect_left(order, (keys[expired], expired))
        order.pop(old)
        new_item = (keys[incoming], incoming)
        new = bisect.bisect_left(order, new_item)
        order.insert(new, new_item)
        displacement.append(abs(old - new))
    return {"width": width, "distinct_keys": len(set(keys)),
            "equal_adjacent_pairs": sum(a == b for a, b in zip(keys, keys[1:])),
            "same_replacement_rank": displacement.count(0),
            "median_replacement_distance": statistics.median(displacement)}


def prepare(observations, work):
    if digest(observations) != OBSERVATIONS_SHA:
        raise ValueError("expected the registered January observation snapshot")
    rows = sorted(struct.iter_unpack("<IHH", observations.read_bytes()), key=itemgetter(0))
    segments = []
    segment_length = WINDOWS + max(WIDTHS) - 1
    for start in SEGMENT_STARTS:
        selected = rows[start:start + segment_length]
        if len(selected) != segment_length:
            raise ValueError("incomplete registered schedule-table segment")
        keys_by_shape = {"flight_duration": [actual for _, _, actual in selected],
                         "duration_diff": [65536 + actual - planned for _, planned, actual in selected]}
        for shape, series in keys_by_shape.items():
            path = key_path(work, shape, start)
            with path.open("xb") as output:
                output.write(struct.pack(f"<{len(series)}I", *series))
            segments.append({"shape": shape, "start": start, "count": len(series), "sha256": digest(path),
                             "first_bucket": selected[0][0], "last_bucket": selected[-1][0],
                             "geometry": [rank_geometry(series, width) for width in WIDTHS]})
    write_json(work / "input-metadata.json", {"observations_sha256": OBSERVATIONS_SHA,
                                            "eligible_rows": len(rows), "segments": segments})


def build(executable, highway):
    if capture(["git", "-C", str(highway), "rev-parse", "HEAD"]).strip() != HIGHWAY_COMMIT:
        raise ValueError("unexpected Highway commit")
    subprocess.run(["git", "-C", str(highway), "diff", "--quiet", "HEAD", "--", "hwy"], check=True)
    if digest(ARCHIVE) != ARCHIVE_SHA:
        raise ValueError("archived candidate source differs from the measured version")
    subprocess.run(["g++", *FLAGS, "-isystem", str(highway), str(HERE / "bench.cpp"),
                    str(highway / "hwy/abort.cc"), "-o", str(executable)],
                   cwd=executable.parent, check=True)
    log = capture([str(executable), "--verify"])
    (executable.parent / "verification.txt").write_text(log, encoding="utf-8", newline="\n")
    print(log, end="", flush=True)


def validate_case(samples, width, shape, seed):
    expected = set(product(METHODS, range(WARMUPS + ROUNDS)))
    actual = {(row["method"], int(row["round"])) for row in samples}
    order = {(int(row["round"]), int(row["order"])) for row in samples}
    if (len(samples) != len(expected) or actual != expected
            or order != set(product(range(WARMUPS + ROUNDS), range(len(METHODS))))
            or any((int(row["windows"]), int(row["width"]), row["shape"], int(row["seed"]))
                   != (WINDOWS, width, shape, seed) or row["verified"] != "true"
                   or int(row["total_ns"]) <= 0 for row in samples)):
        raise ValueError(f"incomplete or unverified case {width} {shape} {seed}")


def benchmark(work, label, binary, cpu, compiler, sources):
    raw = work / f"{label}.csv.gz"
    metadata = work / f"{label}-metadata.json"
    if raw.exists() or metadata.exists():
        raise ValueError(f"measurements already exist for {label}")
    header, samples = None, []
    started = datetime.now(timezone.utc)
    for width, shape, seed in CASES:
        args = [str(binary), str(WINDOWS), str(width), shape, str(seed), str(cpu)]
        if shape in REAL_SHAPES:
            args.append(str(key_path(work, shape, seed)))
        reader = csv.DictReader(io.StringIO(capture(args)))
        case = list(reader)
        if header is not None and header != reader.fieldnames:
            raise ValueError("CSV columns changed between cases")
        header = reader.fieldnames
        validate_case(case, width, shape, seed)
        samples.extend(case)
        print(f"{label}: width {width}, {shape}, input {seed}: {len(case)} verified calls", flush=True)
    finished = datetime.now(timezone.utc)
    output = io.StringIO(newline="")
    writer = csv.DictWriter(output, fieldnames=header, lineterminator="\n")
    writer.writeheader()
    writer.writerows(samples)
    with raw.open("xb") as handle:
        handle.write(gzip.compress(output.getvalue().encode(), mtime=0))
    write_json(metadata, {
        "stage": label, "started_utc": started.isoformat(), "finished_utc": finished.isoformat(),
        "cpu": host_name(), "platform": platform.platform(), "logical_cpu": cpu, "threads": 1,
        "compiler": compiler, "flags": FLAGS, "highway_commit": HIGHWAY_COMMIT, "source_sha256": sources,
        "binary_sha256": digest(binary), "raw_sha256": digest(raw),
        "input_metadata_sha256": digest(work / "input-metadata.json"), "verified_calls": len(samples),
        "widths": WIDTHS, "windows": WINDOWS, "warmups": WARMUPS, "measured_calls_per_method": ROUNDS,
        "model": "gpt-6.2-sol", "tokens": "not captured", "reasoning_setting": "not captured",
        "session_cost": "not captured", "external_compute_spend": 0,
    })


def report(work, label):
    raw = work / f"{label}.csv.gz"
    metadata = json.loads((work / f"{label}-metadata.json").read_text(encoding="utf-8"))
    if (digest(raw) != metadata["raw_sha256"]
            or digest(work / "input-metadata.json") != metadata["input_metadata_sha256"]):
        raise ValueError("measurement or input metadata hash differs from recorded value")
    with gzip.open(raw, "rt", encoding="utf-8", newline="") as handle:
        rows = list(csv.DictReader(handle))
    if len(rows) != len(CASES) * len(METHODS) * (WARMUPS + ROUNDS):
        raise ValueError("unexpected number of samples")
    passed = {name: 0 for name in ("uniform", "flight_duration")}
    marginal = False
    print(f"{label} medians")
    print("width,shape,input,best_reference,reference_ms,candidate_ms,speedup,old_best_reference,old_ratio")
    for width, shape, seed in CASES:
        samples = [row for row in rows if (int(row["width"]), row["shape"], int(row["seed"])) == (width, shape, seed)]
        validate_case(samples, width, shape, seed)
        medians = {method: statistics.median(int(row["total_ns"]) for row in samples
                                             if row["method"] == method and int(row["round"]) >= WARMUPS)
                   for method in METHODS}
        reference = min(REFERENCES, key=medians.__getitem__)
        old = min(FROZEN_REFERENCES, key=medians.__getitem__)
        best, candidate = medians[reference], medians[CANDIDATE]
        print(f"{width},{shape},{seed},{reference},{best / 1e6:.3f},{candidate / 1e6:.3f},"
              f"{best / candidate:.3f},{old},{medians[old] / candidate:.3f}")
        if width == 32 and shape in passed:
            passed[shape] += candidate * 100 <= best * 77
            marginal |= 127 * candidate <= 100 * best <= 133 * candidate
    print(f"Passing width-32 primary inputs by class: {passed}", flush=True)
    return marginal or 2 in passed.values()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    parser.add_argument("--observations", type=Path)
    parser.add_argument("--highway", type=Path)
    parser.add_argument("--cpu", type=int, default=8)
    parser.add_argument("--report-only", action="store_true")
    args = parser.parse_args()
    work = args.work.resolve()
    if args.report_only:
        report(work, "initial")
        if (work / "repeat.csv.gz").exists():
            report(work, "repeat")
        return

    if args.observations is None or args.highway is None:
        parser.error("pass the observation snapshot and Highway checkout to run the benchmark")
    work.mkdir(parents=True, exist_ok=False)
    prepare(args.observations.resolve(), work)
    compiler = capture(["g++", "--version"]).splitlines()[0]
    sources = {path.relative_to(ROOT).as_posix(): digest(path)
               for path in (PROTOCOL, ARCHIVE, HERE / "bench.cpp", Path(__file__).resolve())}
    binary = work / "bench.exe"
    build(binary, args.highway.resolve())
    benchmark(work, "initial", binary, args.cpu, compiler, sources)
    if report(work, "initial"):
        benchmark(work, "repeat", binary, args.cpu, compiler, sources)
        report(work, "repeat")


if __name__ == "__main__":
    main()
