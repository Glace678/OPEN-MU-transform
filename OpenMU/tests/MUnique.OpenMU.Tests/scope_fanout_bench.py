#!/usr/bin/env python3
"""Pair real Season 6 testhosts. Swap only the two production assemblies; preserve every raw run and binary digest."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import tempfile


SAMPLE = re.compile(r"FANOUT mixed=(\w+) steps=5000 players=60 monsters=300 alloc=(\d+) "
                    r"elapsedMs=([\d.]+) opsPerSec=([\d.]+)")
ASSEMBLIES = ("MUnique.OpenMU.GameLogic.dll", "MUnique.OpenMU.GameServer.dll")


def arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline-bin", type=Path, required=True, help="Clean main OpenMU/bin/Release")
    parser.add_argument("--candidate-test", type=Path, required=True, help="Candidate Release MUnique.OpenMU.Tests.dll")
    parser.add_argument("--runs", type=int, default=5, help="Pairs per layout, alternating AB and BA (default: 5)")
    parser.add_argument("--json", type=Path, help="Also save raw samples, medians and assembly hashes here")
    parser.add_argument("--enforce", action="store_true", help="Exit 1 unless both AC-02 thresholds pass both layouts")
    args = parser.parse_args()
    if args.runs < 1:
        parser.error("--runs must be positive")
    return args


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def prepare(args, scratch):
    candidate = args.candidate_test.resolve(strict=True)
    baseline = scratch / "baseline" / candidate.name
    shutil.copytree(candidate.parent, baseline.parent)
    for name in ASSEMBLIES:
        shutil.copy2(args.baseline_bin / name, baseline.parent / name)
    paths = {"main": baseline, "candidate": candidate}
    hashes = {mode: {n: digest(dll.parent / n) for n in (dll.name, *ASSEMBLIES)} for mode, dll in paths.items()}
    if hashes["main"][candidate.name] != hashes["candidate"][candidate.name]:
        raise ValueError("Fixture DLLs differ; do not compare these runs.")
    for name in ASSEMBLIES:
        if hashes["main"][name] == hashes["candidate"][name]:
            raise ValueError(f"Identical production assembly: {name}. Check the build paths.")
    return paths, hashes


def run(dll, layout):
    env = {**os.environ, "OPENMU_FANOUT_BENCH": "1", "OPENMU_FANOUT_LAYOUT": layout, "OPENMU_FANOUT_TRACE": "0"}
    env.setdefault("DOTNET_PROCESSOR_COUNT", "2")
    command = ["dotnet", "vstest", str(dll), "--TestCaseFilter:FullyQualifiedName~LiveSeasonSixFanout",
               "--Logger:console;verbosity=normal"]
    proc = subprocess.run(command, env=env, capture_output=True, text=True, check=False)
    match = SAMPLE.search(proc.stdout)
    if proc.returncode or not match or (match[1] == "True") != (layout == "mixed"):
        raise RuntimeError(f"Missing/failed benchmark: {proc.stdout}\n{proc.stderr}")
    return {"allocatedBytes": int(match[2]), "elapsedMs": float(match[3]), "stepsPerSecond": float(match[4])}


def measure(paths, runs):
    result = {}
    for layout in ("monster", "mixed"):
        rows = {"main": [], "candidate": []}
        for number in range(runs):
            order = tuple(paths) if number % 2 == 0 else tuple(reversed(paths))
            for mode in order:
                rows[mode].append(run(paths[mode], layout))
        medians = {mode: {key: statistics.median(v[key] for v in values) for key in values[0]}
                   for mode, values in rows.items()}
        saved = 1 - medians["candidate"]["allocatedBytes"] / medians["main"]["allocatedBytes"]
        speed = medians["candidate"]["stepsPerSecond"] / medians["main"]["stepsPerSecond"]
        result[layout] = {"samples": rows, "medians": medians, "allocationReduction": saved, "speedup": speed,
                          "targetPassed": saved >= 0.65 and speed >= 2.5}
    return result


def main():
    args = arguments()
    with tempfile.TemporaryDirectory(prefix="openmu-aoi-") as folder:
        paths, hashes = prepare(args, Path(folder))
        result = {"sha256": hashes, "layouts": measure(paths, args.runs)}
    report = json.dumps(result, indent=2)
    print(report)
    if args.json:
        args.json.write_text(report + "\n", encoding="utf-8")
    if args.enforce and not all(layout["targetPassed"] for layout in result["layouts"].values()):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
