"""Build the identical IR weather benchmark against two complete Linux Release CMake/Ninja builds.

Both builds need BUILD_TESTING=ON, CMAKE_EXPORT_COMPILE_COMMANDS=ON and BMDFrameProbe built.
This does not edit either checkout or build directory; all outputs live in a private temp dir.
Example: python3 compare_ir_revisions.py /path/to/baseline-build /path/to/candidate-build --pairs 5 --temp-root /tmp
"""
import argparse
import json
import math
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

SOURCE = Path(__file__).resolve().with_name("IRRevisionBenchmark.cpp")
OPTION_WRAP_SYMBOL = "_ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv"
SCENARIOS = ("lorencia", "crywolf_dry", "crywolf_rain", "devias")


def find_ninja_edge(build):
    for name in ("CMakeFiles/impl-Release.ninja", "build-Release.ninja", "build.ninja"):
        ninja_path = build / name
        if not ninja_path.is_file():
            continue
        ninja = ninja_path.read_text()
        edge = re.search(
            r"^build (?:Release/)?tests/render/(?:Release/)?BMDFrameProbe: ([^\n]+)\n((?:  [^\n]+\n)+)",
            ninja,
            re.M,
        )
        if edge:
            return edge
    raise ValueError("Linux BMDFrameProbe link rule not found in impl-Release.ninja, build-Release.ninja, or build.ninja")


def build_probe(build, scratch):
    database = json.loads((build / "compile_commands.json").read_text())
    recipes = [row for row in database if row["file"].endswith("/BMDFrameProbe.cpp")]
    recipe = next((row for row in recipes if "-O3" in row["command"] or "-DNDEBUG" in row["command"]), recipes[0])
    compile_args = shlex.split(recipe["command"])
    probe_object = scratch / "probe.o"
    compile_args[compile_args.index("-o") + 1] = str(probe_object)
    compile_args[compile_args.index("-c") + 1] = str(SOURCE)
    subprocess.run(compile_args, check=True, cwd=build, stdout=subprocess.DEVNULL)

    edge = find_ninja_edge(build)
    values = dict(line.strip().split(" = ", 1) for line in edge[2].splitlines() if " = " in line)
    objects = edge[1].partition(" |")[0].split()[1:]
    objects = [str(probe_object) if path.endswith("/BMDFrameProbe.cpp.o") else path for path in objects]
    flags = re.sub(r"-Xlinker\s+--dependency-file=\S+", "", values.get("LINK_FLAGS", ""))
    flags = re.sub(r"-Wl,--dependency-file(?:=|,)\S+", "", flags)
    binary = scratch / "probe"
    link = [compile_args[0], *shlex.split(values.get("FLAGS", "")), *shlex.split(flags), *objects, "-o", str(binary)]
    symbols = [s.strip() for s in SOURCE.with_name("IRStreamMeter.symbols").read_text().splitlines() if s.strip()]
    symbols.append(OPTION_WRAP_SYMBOL)
    link.extend(f"-Wl,--wrap={symbol}" for symbol in symbols)
    subprocess.run(link + shlex.split(values["LINK_LIBRARIES"]), cwd=build, check=True)
    for rel in ("src/Release/MUnique.Client.Library.so", "src/MUnique.Client.Library.so"):
        library = build / rel
        if library.is_file():
            (scratch / library.name).symlink_to(library.resolve())
            break
    return binary


def percentile(values, pct):
    ordered = sorted(values)
    if not ordered:
        return 0.0
    rank = (len(ordered) - 1) * pct / 100.0
    lo = math.floor(rank)
    hi = math.ceil(rank)
    if lo == hi:
        return ordered[lo]
    return ordered[lo] + (ordered[hi] - ordered[lo]) * (rank - lo)


def measure(binary, env):
    run = subprocess.run([str(binary)], env=env, cwd=binary.parent, capture_output=True, text=True, check=True)
    counts = {}
    samples = {name: [] for name in SCENARIOS}
    for line in run.stderr.splitlines():
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "counts":
            counts[parts[1]] = (int(parts[2]), int(parts[3]), int(parts[4]))
        elif parts[0] == "sample":
            scenario, heap_calls, wall_us, cpu_us = parts[1], int(parts[2]), float(parts[3]), float(parts[4])
            if heap_calls != 0:
                raise ValueError(f"unexpected heap allocation ({heap_calls}) in {scenario}: {run.stderr}")
            samples[scenario].append((wall_us, cpu_us))
    if set(counts.keys()) != set(SCENARIOS) or any(len(samples[s]) != 17 for s in SCENARIOS):
        raise ValueError(f"unexpected benchmark output: {run.stderr}")
    return counts, samples


def compare(builds, temp_root, pairs):
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", LIBGL_ALWAYS_SOFTWARE="1", MESA_GL_VERSION_OVERRIDE="3.3")
    with tempfile.TemporaryDirectory(dir=temp_root, prefix="ir-revisions-") as name:
        binaries = []
        all_counts = [None, None]
        all_samples = [{s: [] for s in SCENARIOS}, {s: [] for s in SCENARIOS}]
        for index, build in enumerate(builds):
            scratch = Path(name) / str(index)
            scratch.mkdir()
            binaries.append(build_probe(build.resolve(), scratch))
        for pair in range(pairs):
            for index in ((0, 1) if pair % 2 == 0 else (1, 0)):
                counts, samples = measure(binaries[index], env)
                all_counts[index] = counts
                for s in SCENARIOS:
                    all_samples[index][s].extend(samples[s])
        for s in SCENARIOS:
            a_draws, a_mat, a_ubo = all_counts[0][s]
            b_draws, b_mat, b_ubo = all_counts[1][s]
            a_wall = [row[0] for row in all_samples[0][s]]
            b_wall = [row[0] for row in all_samples[1][s]]
            a_cpu = [row[1] for row in all_samples[0][s]]
            b_cpu = [row[1] for row in all_samples[1][s]]
            print(f"[{s}] ({len(a_wall)} frames/rev across {pairs} alternating A/B pairs)")
            print(f"  IRDraws: {a_draws} -> {b_draws} | IRBreakMatrix: {a_mat} -> {b_mat} | UpdateUniformBlock: {a_ubo} -> {b_ubo}")
            for metric, a_vals, b_vals in (("wall", a_wall, b_wall), ("cpu ", a_cpu, b_cpu)):
                a50, a95, a99 = percentile(a_vals, 50), percentile(a_vals, 95), percentile(a_vals, 99)
                b50, b95, b99 = percentile(b_vals, 50), percentile(b_vals, 95), percentile(b_vals, 99)
                ratio = a50 / b50 if b50 > 0 else float("inf")
                print(
                    f"  {metric} us: p50 {a50:.2f} -> {b50:.2f} ({ratio:.2f}x) | "
                    f"p95 {a95:.2f} -> {b95:.2f} | p99 {a99:.2f} -> {b99:.2f}"
                )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--temp-root", type=Path)
    parser.add_argument("--pairs", type=int, default=5)
    options = parser.parse_args()
    if options.pairs < 2:
        parser.error("--pairs must be at least 2 for alternating order")
    compare([options.baseline, options.candidate], options.temp_root, options.pairs)
