#!/usr/bin/env python3
"""Run the real native client's particle, ribbon, light and sprite paths at fixed/VRR cadence.

Requires a built Linux/Ninja Main with BUILD_TESTING and ENABLE_FRAMEBUFFER_CAPTURE_TESTS.
The fixture uses a 32×32 white sprite and a patterned ribbon OZT. No game data or network are needed.
"""
import argparse
import os
from pathlib import Path
import shlex
import struct
import tempfile

from run_native_storm import run

SOURCE = Path(__file__).with_name("NativeMotion.cpp")
MODELS = ("30", "60", "144", "240", "variable")


def link(ninja, build, scratch):
    commands = run([ninja, "-t", "commands", "src/Main"], cwd=build).splitlines()
    compile_args = next(shlex.split(line) for line in commands if "-c " in line and
                        line.endswith("/tests/ui/OptionsRenderProof.cpp"))
    link_line = next(line for line in commands if line.startswith(": && ") and
                     " -o src/Main " in line and "OptionsRenderProof.cpp.o" in line)
    probe = scratch / "motion.o"
    executable = build / "src" / "Main-native-terrain-motion"
    for flag in ("-MT", "-MF", "-o"):
        if flag in compile_args:
            i = compile_args.index(flag)
            del compile_args[i:i+2]
    compile_args = [str(SOURCE) if s.endswith("/tests/ui/OptionsRenderProof.cpp") else s
                    for s in compile_args if s not in ("-MD", "-MMD")]
    run(compile_args + ["-o", str(probe)], cwd=build)
    link_args = shlex.split(link_line.removeprefix(": && ").split(" && ", 1)[0])
    link_args = [str(probe) if s.endswith("/OptionsRenderProof.cpp.o") else s
                 for s in link_args if not s.startswith("-Wl,-Map=")]
    link_args[link_args.index("-o")+1] = str(executable)
    run(link_args + ["-Wl,--wrap=_ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv",
                     "-Wl,--wrap=glDrawElements"], cwd=build)
    return executable


def sample(exe, root, baseline):
    cfg = root / "config.ini"
    cfg.write_text("[Window]\nWidth=800\nHeight=600\nWindowed=1\n[UI]\nLocale=en\n"
                   "[Audio]\nMusicVolume=0\nSoundVolume=0\n[Render]\nCoreProfile=1\n")
    side = 32
    (root / "motion.OZT").write_bytes(bytes(16)+struct.pack("<hhBB",side,side,32,0)+
                                       bytes((210,230,250,255))*side*side)
    ribbon = bytes(value for y in range(side) for x in range(side)
                   for value in (50+(x*3+y*7)%176, 20+(x*9+y*5)%200,
                                 20+(x*7+y*2)%230, 255))
    (root / "ribbon.OZT").write_bytes(bytes(16)+struct.pack("<hhBB",side,side,32,0)+ribbon)
    env = {**os.environ, "MU_OPTIONS_RENDER_PROOF": "1", "MU_CONFIG_FILE": str(cfg),
           "SDL_VIDEODRIVER": "offscreen", "SDL_AUDIODRIVER": "dummy",
           "LIBGL_ALWAYS_SOFTWARE": "1", "LP_NUM_THREADS": "2"}
    if baseline:
        env["MU_NATIVE_MOTION_BASELINE"] = "1"
    all_samples = {}
    for rate in MODELS:
        log = run([str(exe)], cwd=root, env={**env, "MU_NATIVE_MOTION_RATE": rate})
        rows = [line for line in log.splitlines() if line.startswith("MOTION")]
        print(rate, "\n  ".join(rows), flush=True)
        snapshots = [list(map(float,row.split(",")[1:])) for row in rows if row.startswith("MOTION,")]
        if len(snapshots) != 2:
            raise RuntimeError(f"{rate}: missing checkpoint")
        all_samples[rate] = snapshots
    return all_samples


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("build", type=Path)
    args.add_argument("--ninja", default="ninja")
    args.add_argument("--baseline", action="store_true", help="demonstrate the old divergence without asserting parity")
    opts = args.parse_args()
    with tempfile.TemporaryDirectory(prefix="openmu-motion-") as temp:
        root = Path(temp)
        samples = sample(link(opts.ninja, opts.build.resolve(), root), root, opts.baseline)
    # Only fixed simulation-state quantities. Last two columns count nonzero particle and ribbon pixels.
    columns = ("ms","px","py","pz","scale","particle life","particle live",
               "jx","jy","jz","joint life","joint blue","ribbon segments","joint live",
               "red light","green light","blue light","sprites","reused slot")
    worst = 0.
    for rate in MODELS[1:]:
        for expected, measured in zip(samples["30"],samples[rate],strict=True):
            for column, a,b in zip(columns,expected[:-2],measured[:-2],strict=True):
                tolerance = 0.002 if column in ("px","py","pz","jx","jy","jz") else 1e-5
                worst = max(worst,abs(a-b))
                if not opts.baseline and abs(a-b)>tolerance:
                    raise RuntimeError(f"{rate} @ {measured[0]:g} ms {column}: {b:g}, expected {a:g}")
    print(f"maximum state difference: {worst:.8g}")


if __name__ == "__main__":
    main()
