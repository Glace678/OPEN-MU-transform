"""Link the same measurement driver against a separate baseline native Release/Ninja build (Linux)."""
import argparse
import json
from pathlib import Path
import shlex
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="built baseline; export compile_commands.json")
    parser.add_argument("output", type=Path, help="new writable directory for the scalar probe")
    parser.add_argument("--ninja", default="ninja")
    args = parser.parse_args()
    build, out = args.build.resolve(), args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    driver = Path(__file__).resolve().with_name("TextureBatchProbe.cpp")
    commands = json.loads((build / "compile_commands.json").read_text())
    entry = next(row for row in commands if row["file"].endswith("tests/render/BMDInstanceContract.cpp"))
    flags = entry.get("arguments") or shlex.split(entry["command"])
    obj = str(out / "baseline-probe.o")
    compile_args = [*flags[:flags.index("-o")], "-DMU_BITMAP_SCALAR_REFERENCE", "-c", str(driver), "-o", obj]
    subprocess.run(compile_args, cwd=entry["directory"], check=True)

    output = subprocess.check_output([args.ninja, "-C", str(build), "-t", "commands", "BMDInstanceContract"],
                                     text=True)
    link = shlex.split(output.splitlines()[-1])
    if link[:2] == [":", "&&"]:
        link = link[2:]
    if link[-2:] == ["&&", ":"]:
        link = link[:-2]
    i = next(i for i, arg in enumerate(link) if arg.endswith("/BMDInstanceContract.cpp.o"))
    link[i] = obj
    link[link.index("-o") + 1] = str(out / "baseline-probe")
    # Never overwrite the baseline target's build metadata.
    for i, arg in enumerate(link):
        if arg.startswith("--dependency-file="):
            link[i] = "--dependency-file=" + str(out / "baseline-link.d")
    subprocess.run(link, cwd=build, check=True)
    print(out / "baseline-probe")


if __name__ == "__main__":
    main()
