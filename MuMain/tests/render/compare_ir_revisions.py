"""Build the identical IR benchmark against two complete Linux Release CMake/Ninja builds.

Both builds need BUILD_TESTING=ON, CMAKE_EXPORT_COMPILE_COMMANDS=ON and BMDFrameProbe built.
This does not edit either checkout or build directory; all outputs live in a private temp dir.
Example: python3 compare_ir_revisions.py /path/to/main-build /path/to/candidate-build --temp-root /tmp
"""
import argparse
import json
import os
from pathlib import Path
import re
import shlex
import statistics
import subprocess
import tempfile

SOURCE = Path(__file__).resolve().with_name("IRRevisionBenchmark.cpp")


def build_probe(build, scratch):
    database = json.loads((build / "compile_commands.json").read_text())
    recipe = next(row for row in database if row["file"].endswith("/BMDFrameProbe.cpp"))
    compile_args = shlex.split(recipe["command"])
    probe_object = scratch / "probe.o"
    compile_args[compile_args.index("-o") + 1] = str(probe_object)
    compile_args[compile_args.index("-c") + 1] = str(SOURCE)
    subprocess.run(compile_args, check=True, cwd=build, stdout=subprocess.DEVNULL)
    ninja = (build / "build.ninja").read_text()
    edge = re.search(r"^build tests/render/BMDFrameProbe: ([^\n]+)\n((?:  [^\n]+\n)+)", ninja, re.M)
    if not edge:
        raise ValueError("Linux BMDFrameProbe link rule not found")
    values = dict(line.strip().split(" = ", 1) for line in edge[2].splitlines() if " = " in line)
    objects = edge[1].partition(" |")[0].split()[1:]
    objects = [str(probe_object) if path.endswith("/BMDFrameProbe.cpp.o") else path for path in objects]
    # The original --dependency-file belongs to the supplied build, not to this benchmark.
    flags = re.sub(r"-Xlinker\s+--dependency-file=\S+", "", values.get("LINK_FLAGS", ""))
    flags = re.sub(r"-Wl,--dependency-file(?:=|,)\S+", "", flags)
    binary = scratch / "probe"
    link = [compile_args[0], *shlex.split(values.get("FLAGS", "")), *shlex.split(flags), *objects, "-o", str(binary)]
    symbols = SOURCE.with_name("IRStreamMeter.symbols").read_text().splitlines()
    link.extend(f"-Wl,--wrap={symbol}" for symbol in symbols)
    subprocess.run(link + shlex.split(values["LINK_LIBRARIES"]), cwd=build, check=True)
    library = build / "src/MUnique.Client.Library.so"
    if library.is_file():
        (scratch / library.name).symlink_to(library.resolve())
    return binary


def measure(binary, expected, env):
    run = subprocess.run([str(binary)], env=env, cwd=binary.parent, capture_output=True, text=True, check=True)
    lines = [line.split() for line in run.stderr.splitlines() if line.startswith("sample ")]
    if len(lines) != 17 or any(int(row[1]) != expected or int(row[2]) != 0 for row in lines):
        raise ValueError(f"unexpected bytes, allocation, or sample count: {run.stderr}")
    return [tuple(map(float, row[3:])) for row in lines]


def compare(builds, temp_root, pairs):
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", LIBGL_ALWAYS_SOFTWARE="1", MESA_GL_VERSION_OVERRIDE="3.3")
    with tempfile.TemporaryDirectory(dir=temp_root, prefix="ir-revisions-") as name:
        binaries, results = [], [[], []]
        for index, build in enumerate(builds):
            scratch = Path(name) / str(index)
            scratch.mkdir()
            binaries.append(build_probe(build.resolve(), scratch))
        for pair in range(pairs):
            for index in ((0, 1) if pair % 2 == 0 else (1, 0)):
                results[index].extend(measure(binaries[index], (2160000, 1440000)[index], env))
        for i, label in enumerate(("assembly", "assembly+driver/wall", "assembly+driver/thread CPU")):
            a, b = (statistics.median(row[i] for row in observations) for observations in results)
            print(f"{label}: {a:.2f} -> {b:.2f} us, {a / b:.3f}x ({len(results[0])} frames per revision)")
        print("dynamic VBO: 2160000 -> 1440000 bytes; client C/C++ heap calls: zero in every measured frame")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--temp-root", type=Path)
    parser.add_argument("--pairs", type=int, default=6)
    options = parser.parse_args()
    if options.pairs < 2:
        parser.error("--pairs must be at least 2 for alternating order")
    compare([options.baseline, options.candidate], options.temp_root, options.pairs)
