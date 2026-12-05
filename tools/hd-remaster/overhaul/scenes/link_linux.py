"""Link the offline proof in a separate output directory; never invokes Ninja build."""

import argparse
from pathlib import Path
import shlex
import subprocess

PROOF_MARKER = (
    '#if defined(MU_OPTIONS_RENDER_PROOF)\n    if (const char* scene = std::getenv("MU_TYPOGRAPHY_FRAME_PROOF"))'
)
MAIN_OBJECT = 'src/CMakeFiles/Main.dir/source/App/Platform/Windows/Winmain.cpp.o'
WINMAIN = 'src/source/App/Platform/Windows/Winmain.cpp'


def link(build: Path, out: Path, core: Path) -> None:
    cache = {}
    for row in (build / 'CMakeCache.txt').read_text().splitlines():
        key, sep, value = row.partition('=')
        if sep and ':' in key:
            cache[key.split(':', 1)[0]] = value
    source = Path(cache['CMAKE_HOME_DIRECTORY'])
    if cache['CMAKE_GENERATOR'] != 'Ninja' or not (build / 'src/Main').is_file():
        raise SystemExit('Require a completed single-configuration native Linux Ninja build.')
    ninja = cache['CMAKE_MAKE_PROGRAM']

    def commands(target):
        return subprocess.check_output([ninja, '-t', 'commands', target], cwd=build, text=True).splitlines()

    line = next(row for row in reversed(commands(MAIN_OBJECT)) if ' -c ' in row and 'Winmain.cpp' in row)
    compile_args = shlex.split(line)
    source_arg = compile_args[-1]
    original = (source / WINMAIN).read_text()
    if original.count(PROOF_MARKER) != 1:
        raise ValueError('the tracked acceptance hook was not found exactly once')
    out.mkdir(parents=True, exist_ok=False)
    (out / 'Winmain.cpp').write_text(
        original.replace(
            PROOF_MARKER, '#if 1\n    if (const char* scene = std::getenv("MU_HD_WORLD_FRAME_PROOF"))'
        ).replace('RunTypographyFrameProof', 'RunHDWorldFrameProof')
    )
    for unit, file in (('Winmain', out / 'Winmain.cpp'), ('HDWorldFrameProof', core)):
        obj = str(out / (unit + '.o'))
        replacements = {
            source_arg: str(file),
            MAIN_OBJECT: obj,
            MAIN_OBJECT + '.d': obj + '.d',
        }
        args = [replacements.get(argument, argument) for argument in compile_args]
        subprocess.run(args, cwd=build, check=True)
    line = next(row for row in reversed(commands('src/Main')) if ' -o src/Main ' in row)
    args = shlex.split(line.split('&&')[1].strip())
    args.insert(1, '-rdynamic')
    for i, a in enumerate(args):
        if a == MAIN_OBJECT:
            args[i] = str(out / 'Winmain.o')
        elif a == 'src/Main':
            args[i] = str(out / 'Main-scene-proof')
        elif a.startswith('-Wl,-Map,'):
            args[i] = '-Wl,-Map,' + str(out / 'proof.map')
        elif a.startswith('--dependency-file='):
            args[i] = '--dependency-file=' + str(out / 'proof-link.d')
    args.insert(args.index(str(out / 'Winmain.o')) + 1, str(out / 'HDWorldFrameProof.o'))
    subprocess.run(args, cwd=build, check=True)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('build', type=Path)
    cli.add_argument('out', type=Path)
    a = cli.parse_args()
    link(a.build.resolve(), a.out.resolve(), Path(__file__).with_name('HDWorldFrameProof.cpp').resolve())
