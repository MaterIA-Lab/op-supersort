"""Build and run the rolling slot-state screen or summarize its saved samples."""

import argparse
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
PROTOCOL = ROOT / "runs/2026-11-29-rolling-slot-state/protocol.md"
ORIGINAL = HERE.parent / "rolling-rank-chunks/bench.cpp"
VALIDATION = HERE.parent / "rolling-window-validation/bench.cpp"
ARCHIVED = {
    ORIGINAL: "44e244ae4ac34ebc33bf55000644d22a19c261fb03bb7a2b31b0d18d249d4306",
    VALIDATION: "2d88413e69ef372638f936143c413d331fdb1e03333b0adc32a29128b2f6b3d3",
}
OBSERVATIONS_SHA = "bc5c4b324ced2fd550201ce9aad931a3e3f1cb83b2c07d2cc52154d7f7404c29"
HIGHWAY_COMMIT = "a3f6f68fcc368e5e3025ca25805eabda9d8a456f"
FLAGS = "-O3 -march=znver3 -std=c++20 -DNDEBUG -Wall -Wextra -Wpedantic".split()
WINDOWS, WARMUPS, ROUNDS = 131072, 2, 7
DEVELOPMENT = tuple(product((32, 64), ("uniform", "keys16"), (621137, 932791)))
HOLDOUT = ((32, "uniform", 1472113), (32, "uniform", 1847901),
           (32, "flight_duration", 131135), (32, "flight_duration", 262270))
REFERENCES = ("window_vq", "rolling_stream", "union_pack", "index_shift_cached",
              "index_shift_stream", "index_blend_cached", "index_blend_stream")
CANDIDATES = ("slots_cached", "slots_stream")
DIAGNOSTICS = ("replay_cached", "replay_stream")
METHODS = (*REFERENCES, *CANDIDATES, *DIAGNOSTICS)


def digest(path):
    with path.open("rb") as handle:
        return hashlib.file_digest(handle, "sha256").hexdigest()


def capture(command):
    return subprocess.check_output(command, encoding="utf-8")


def write_json(path, data):
    with path.open("x", encoding="utf-8", newline="\n") as handle:
        json.dump(data, handle, indent=2)
        handle.write("\n")


def processor():
    import winreg

    with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                        r"HARDWARE\DESCRIPTION\System\CentralProcessor\0") as key:
        return winreg.QueryValueEx(key, "ProcessorNameString")[0].strip()


def build(work, highway):
    if capture(["git", "-C", str(highway), "rev-parse", "HEAD"]).strip() != HIGHWAY_COMMIT:
        raise ValueError("unexpected Highway revision")
    subprocess.run(["git", "-C", str(highway), "diff", "--quiet", "HEAD", "--", "hwy"], check=True)
    for archive, sha in ARCHIVED.items():
        if digest(archive) != sha:
            raise ValueError(f"archived reference source changed: {archive.parent.name}")
    # Extract the archived index update implementations without their driver.
    code = VALIDATION.read_text(encoding="utf-8")
    start = code.index("template <std::size_t Width>\nPositions index_positions")
    stop = code.index("template <std::size_t Width>\nconstexpr std::array validation_methods")
    reference = work / "index-reference.inc"
    reference.write_text(code[start:stop], encoding="utf-8", newline="\n")
    binary = work / "bench.exe"
    subprocess.run(["g++", *FLAGS, "-I", str(work), "-isystem", str(highway), str(HERE / "bench.cpp"),
                    str(highway / "hwy/abort.cc"), "-o", str(binary)], cwd=work, check=True)
    log = capture([str(binary), "--verify"])
    (work / "verification.txt").write_text(log, encoding="utf-8", newline="\n")
    print(log, end="", flush=True)
    return binary, digest(reference)


def prepare_holdout(work, source):
    if digest(source) != OBSERVATIONS_SHA:
        raise ValueError("expected the registered January flight observations")
    rows = sorted(struct.iter_unpack("<IHH", source.read_bytes()), key=itemgetter(0))
    inputs = []
    for width, shape, start in HOLDOUT:
        if shape != "flight_duration":
            continue
        count = WINDOWS + width - 1
        selection = rows[start:start + count]
        if len(selection) != count:
            raise ValueError("incomplete registered flight segment")
        path = work / f"{shape}-{start}.bin"
        with path.open("xb") as handle:
            handle.write(struct.pack(f"<{count}I", *(row[2] for row in selection)))
        inputs.append({"start": start, "count": count, "sha256": digest(path),
                       "first_bucket": selection[0][0], "last_bucket": selection[-1][0]})
    metadata = work / "holdout-inputs.json"
    write_json(metadata, {"observations_sha256": OBSERVATIONS_SHA, "segments": inputs})
    return digest(metadata)


def validate(samples, width, shape, seed):
    expected_methods = set(product(METHODS, range(WARMUPS + ROUNDS)))
    actual_methods = {(row["method"], int(row["round"])) for row in samples}
    order = {(int(row["round"]), int(row["order"])) for row in samples}
    if (len(samples) != len(expected_methods) or actual_methods != expected_methods
            or order != set(product(range(WARMUPS + ROUNDS), range(len(METHODS))))
            or any((int(row["windows"]), int(row["width"]), row["shape"], int(row["seed"]))
                   != (WINDOWS, width, shape, seed) or row["verified"] != "true"
                   or int(row["total_ns"]) <= 0 for row in samples)):
        raise ValueError(f"incomplete or unverified case {width} {shape} {seed}")


def benchmark(work, binary, stage, cases, metadata):
    header, samples = None, []
    started = datetime.now(timezone.utc)
    for width, shape, seed in cases:
        command = [str(binary), str(WINDOWS), str(width), shape, str(seed), str(metadata["logical_cpu"])]
        if shape == "flight_duration":
            command.append(str(work / f"{shape}-{seed}.bin"))
        reader = csv.DictReader(io.StringIO(capture(command)))
        data = list(reader)
        if header is not None and header != reader.fieldnames:
            raise ValueError("CSV columns changed between cases")
        header = reader.fieldnames
        validate(data, width, shape, seed)
        samples.extend(data)
        print(f"{stage}: width {width}, {shape}, input {seed}: {len(data)} verified calls", flush=True)
    finished = datetime.now(timezone.utc)
    csv_text = io.StringIO(newline="")
    writer = csv.DictWriter(csv_text, fieldnames=header, lineterminator="\n")
    writer.writeheader()
    writer.writerows(samples)
    raw = work / f"{stage}.csv.gz"
    with raw.open("xb") as handle:
        handle.write(gzip.compress(csv_text.getvalue().encode(), mtime=0))
    write_json(work / f"{stage}-metadata.json", {
        **metadata, "stage": stage, "started_utc": started.isoformat(), "finished_utc": finished.isoformat(),
        "raw_sha256": digest(raw), "verified_calls": len(samples),
    })


def report(work, stage, cases):
    raw = work / f"{stage}.csv.gz"
    metadata = json.loads((work / f"{stage}-metadata.json").read_text(encoding="utf-8"))
    if digest(raw) != metadata["raw_sha256"]:
        raise ValueError("raw sample digest differs from the recorded value")
    if stage == "holdout" and digest(work / "holdout-inputs.json") != metadata["input_metadata_sha256"]:
        raise ValueError("holdout input metadata digest differs from the recorded value")
    with gzip.open(raw, "rt", encoding="utf-8", newline="") as handle:
        rows = list(csv.DictReader(handle))
    if len(rows) != len(cases) * len(METHODS) * (WARMUPS + ROUNDS):
        raise ValueError("unexpected number of measured calls")
    passed = dict.fromkeys(CANDIDATES, 0)
    print(f"{stage} medians")
    print("width,shape,seed,best_reference,ref_ms,cached_ms,stream_ms,cached_ratio,stream_ratio,"
          "replay_cached_ms,replay_stream_ms,replay_ratio")
    for width, shape, seed in cases:
        samples = [row for row in rows if (int(row["width"]), row["shape"], int(row["seed"])) == (width, shape, seed)]
        validate(samples, width, shape, seed)
        medians = {method: statistics.median(int(row["total_ns"]) for row in samples
                                             if row["method"] == method and int(row["round"]) >= WARMUPS)
                   for method in METHODS}
        winner = min(REFERENCES, key=medians.__getitem__)
        reference = medians[winner]
        cached, stream = (medians[name] for name in CANDIDATES)
        replay_cached, replay_stream = (medians[name] for name in DIAGNOSTICS)
        print(f"{width},{shape},{seed},{winner},{reference / 1e6:.3f},{cached / 1e6:.3f},{stream / 1e6:.3f},"
              f"{reference / cached:.3f},{reference / stream:.3f},{replay_cached / 1e6:.3f},"
              f"{replay_stream / 1e6:.3f},{reference / min(replay_cached, replay_stream):.3f}")
        if stage == "holdout" or (width == 32 and shape == "uniform"):
            for name in CANDIDATES:
                passed[name] += medians[name] * 100 <= reference * 77
    print(f"Passing primary comparisons: {passed}", flush=True)
    return {name for name, count in passed.items() if count == (2 if stage == "development" else 4)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    parser.add_argument("--highway", type=Path)
    parser.add_argument("--observations", type=Path)
    parser.add_argument("--cpu", type=int, default=8)
    parser.add_argument("--report-only", action="store_true")
    args = parser.parse_args()
    work = args.work.resolve()
    if args.report_only:
        eligible = report(work, "development", DEVELOPMENT)
        if (work / "holdout.csv.gz").exists():
            print(f"Confirmed variants: {sorted(eligible & report(work, 'holdout', HOLDOUT))}")
        return

    if args.highway is None or args.observations is None:
        parser.error("pass the Highway checkout and flight observations for any qualifying holdout")
    work.mkdir(parents=True, exist_ok=False)
    sources = {path.relative_to(ROOT).as_posix(): digest(path)
               for path in (PROTOCOL, ORIGINAL, VALIDATION, HERE / "bench.cpp", Path(__file__).resolve())}
    binary, extracted = build(work, args.highway.resolve())
    metadata = {"cpu": processor(), "platform": platform.platform(), "logical_cpu": args.cpu, "threads": 1,
                "compiler": capture(["g++", "--version"]).splitlines()[0], "flags": FLAGS,
                "highway_commit": HIGHWAY_COMMIT, "source_sha256": sources, "extracted_reference_sha256": extracted,
                "binary_sha256": digest(binary), "windows": WINDOWS, "warmups": WARMUPS,
                "measured_calls_per_method": ROUNDS, "model": "gpt-6.2-sol", "tokens": "not captured",
                "reasoning_setting": "not captured", "session_cost": "not captured", "external_compute_spend": 0}
    benchmark(work, binary, "development", DEVELOPMENT, metadata)
    eligible = report(work, "development", DEVELOPMENT)
    if eligible:
        input_sha = prepare_holdout(work, args.observations.resolve())
        benchmark(work, binary, "holdout", HOLDOUT, {**metadata, "input_metadata_sha256": input_sha})
        print(f"Confirmed variants: {sorted(eligible & report(work, 'holdout', HOLDOUT))}")


if __name__ == "__main__":
    main()
