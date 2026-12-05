#!/usr/bin/env python3
"""Link the same native stress probe against two already-built Linux/Ninja clients.

Configure both with BUILD_TESTING=ON, ENABLE_FRAMEBUFFER_CAPTURE_TESTS=ON,
and the same release flags. Build their Main targets before running this script.
No source/installed game data, CMake changes, proprietary assets or screenshots.
"""
import argparse
import csv
import os
from pathlib import Path
import shlex
import statistics
import struct
import subprocess
import tempfile

SOURCE = Path(__file__).with_name("NativeStorm.cpp")
METRICS = (
    "frame", "update_ms", "submit_ms", "gl_drain_ms", "light_bytes", "all_buffer_payload_bytes",
    "terrain_buffer_payload_bytes", "effects_buffer_payload_bytes",
    "light_updates", "draw_calls", "ir_draws", "joint_draws", "particle_draws", "joint_ir_draws", "particle_ir_draws",
    "ir_vertices", "joint_ir_vertices", "live_particles", "live_multi_segment_joints", "joint_segments",
    "terrain_tiles_submitted", "retained_joint_indices",
)


def run(argv, *, cwd=None, env=None, timeout=180):
    p = subprocess.run(argv, cwd=cwd, env=env, text=True, capture_output=True, timeout=timeout)
    if p.returncode:
        raise RuntimeError(f"{shlex.join(argv[:2])} exited {p.returncode}\n{p.stdout[-5000:]}\n{p.stderr[-5000:]}")
    return p.stdout


def link(ninja, build, scratch, variant):
    commands = run([ninja, "-t", "commands", "src/Main"], cwd=build).splitlines()
    try:
        compile_cmd = next(shlex.split(line) for line in commands if "-c " in line and
                           line.endswith("/tests/ui/OptionsRenderProof.cpp"))
        link_line = next(line for line in commands if line.startswith(": && ") and
                         " -o src/Main " in line and "OptionsRenderProof.cpp.o" in line)
    except StopIteration as exc:
        raise RuntimeError(f"{build}: native Main needs framebuffer tests enabled and Ninja build rules") from exc

    probe = scratch / f"{variant}.o"
    executable = build / "src" / "Main-native-terrain-storm"
    compiler_args = []
    i = 0
    while i < len(compile_cmd):
        value = compile_cmd[i]
        if value in ("-MT", "-MF", "-o"):
            i += 2
            continue
        if value not in ("-MD", "-MMD"):
            compiler_args.append(str(SOURCE) if value.endswith("/tests/ui/OptionsRenderProof.cpp") else value)
        i += 1
    run(compiler_args + ["-o", str(probe)], cwd=build)

    link_args = shlex.split(link_line.removeprefix(": && ").split(" && ", 1)[0])
    link_args = [str(probe) if value.endswith("/OptionsRenderProof.cpp.o") else value for value in link_args]
    link_args[link_args.index("-o") + 1] = str(executable)
    link_args = [value for value in link_args if not value.startswith("-Wl,-Map=")]
    link_args += ["-Wl,--wrap=SDL_GL_GetProcAddress", "-Wl,--wrap=glDrawElements",
                  "-Wl,--wrap=_ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv"]
    run(link_args, cwd=build)
    return executable


def assets(work, mixed):
    side = 32
    for i in range(9):
        pixels = bytearray()
        for y in range(side):
            for x in range(side):
                distance = ((x - 15.5) ** 2 + (y - 15.5) ** 2) ** 0.5 / 22.0
                # OZT stored B,G,R,A with the native TGA loader reading 32-bit texels.
                if i:
                    lum = int(70 * (1.0 - min(1.0, distance)))
                    pixels += bytes((min(255, lum + i * 9), lum + i * 5, lum + i * 3, 185))
                else:
                    grain = ((x * 7 + y * 13) % 16)
                    pixels += bytes((70 + grain, 104 + grain, 98 + grain, 255))
        if mixed and 1 <= i <= 6:
            from io import BytesIO
            from PIL import Image
            rgb = bytearray()
            for b, g, r in zip(pixels[::4], pixels[1::4], pixels[2::4], strict=True):
                rgb.extend((r, g, b))
            container = BytesIO()
            Image.frombytes("RGB", (side, side), bytes(rgb)).save(container, "JPEG", quality=95, subsampling=0)
            (work / f"storm-{i}.OZJ").write_bytes(bytes(24) + container.getvalue())
        else:
            (work / f"storm-{i}.OZT").write_bytes(bytes(16) + struct.pack("<hhBB", side, side, 32, 0) + pixels)


def sample(exe, rate, frames, view, env, output, sort=0, mixed=False):
    with tempfile.TemporaryDirectory(prefix="openmu-native-storm-data-") as temp:
        work = Path(temp)
        cfg = work / "config.ini"
        cfg.write_text("[Window]\nWidth=1280\nHeight=720\nWindowed=1\n[UI]\nLocale=en\n"
                       "[Audio]\nMusicVolume=0\nSoundVolume=0\n[Render]\nCoreProfile=1\n"
                       f"SortParticleDraws={sort}\n", encoding="utf-8")
        assets(work, mixed)
        proc_env = {**env, "MU_OPTIONS_RENDER_PROOF": "1", "MU_CONFIG_FILE": str(cfg),
                    "MU_NATIVE_STORM_RATE": str(rate), "MU_NATIVE_STORM_FRAMES": str(frames)}
        if mixed:
            proc_env["MU_NATIVE_STORM_MIXED"] = "1"
        else:
            proc_env.pop("MU_NATIVE_STORM_MIXED", None)
        if view == "regular":
            proc_env["MU_NATIVE_STORM_REGULAR"] = "1"
        else:
            proc_env.pop("MU_NATIVE_STORM_REGULAR", None)
        log = run([str(exe)], cwd=work, env=proc_env)
        output.write_text(log, encoding="utf-8")
        driver = next(line.split(",", 1)[1] for line in log.splitlines() if line.startswith("STORM_DRIVER,"))
        if driver.rsplit(",", 1)[-1] != "1280x720":
            raise RuntimeError(f"unexpected actual render size: {driver}")
        rows = []
        for line in log.splitlines():
            if line.startswith("STORM_FRAME,"):
                cols = line.split(",")[1:]
                if len(cols) != len(METRICS):
                    raise RuntimeError(f"bad metrics row: {line}")
                row = dict(zip(METRICS, map(float, cols), strict=True))
                row["through_gl_drain_ms"] = row["update_ms"] + row["submit_ms"] + row["gl_drain_ms"]
                rows.append(row)
        if len(rows) != frames:
            raise RuntimeError(f"expected {frames} rows; got {len(rows)}")
        return driver, rows


def pixel_parity(exe, args, env):
    """Compare the same candidate simulation with and without the retained GPU ribbon path."""
    import hashlib
    from PIL import Image, ImageChops
    for view in args.view:
        for rate in args.rate:
            paths = []
            for name in ("gpu", "legacy"):
                tag = f"{view}-{rate}-{name}"
                path = args.output.resolve() / f"{tag}.ppm"
                proof_env = {**env, "MU_NATIVE_STORM_PIXEL_PROOF": str(path)}
                proof_env.pop("MU_LEGACY_JOINT_STREAM", None)
                if name == "legacy":
                    proof_env["MU_LEGACY_JOINT_STREAM"] = "1"
                _, rows = sample(exe, rate, 1, view, proof_env, args.output / f"{tag}.log", args.sort, args.mixed)
                if bool(rows[0]["retained_joint_indices"]) != (name == "gpu"):
                    raise RuntimeError("expected retained geometry only on the GPU path")
                paths.append(path)
            with Image.open(paths[0]) as gpu, Image.open(paths[1]) as legacy:
                r, g, b = ImageChops.difference(gpu, legacy).split()
                hist = ImageChops.lighter(ImageChops.lighter(r, g), b).histogram()
                differing = sum(hist[1:])
                peak = max(i for i, n in enumerate(hist) if n)
            print(f"{view} {rate}: {differing} differing RGB pixels, max channel difference {peak}; "
                  f"SHA256 GPU {hashlib.sha256(paths[0].read_bytes()).hexdigest()} original "
                  f"{hashlib.sha256(paths[1].read_bytes()).hexdigest()}", flush=True)
            if differing:
                raise RuntimeError("retained ribbon framebuffer was not pixel-identical")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path, help="CMake/Ninja build directory for original origin/main")
    parser.add_argument("candidate", type=Path, help="CMake/Ninja build directory for candidate")
    parser.add_argument("--ninja", default="ninja")
    parser.add_argument("--rate", nargs="+", type=int, default=[25, 144], help="0 runs a deterministic VRR trace")
    parser.add_argument("--view", nargs="+", choices=("regular", "bypass"), default=["regular", "bypass"])
    parser.add_argument("--mixed", action="store_true", help="six RGB + two RGBA textures, requires Pillow")
    parser.add_argument("--sort", type=int, choices=(0, 1), default=0)
    parser.add_argument("--parity", action="store_true",
                        help="compare candidate GPU vs legacy ribbon RGB pixels (Pillow), not timing")
    parser.add_argument("--frames", type=int, default=36)
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    env = {**os.environ, "SDL_VIDEODRIVER": "offscreen", "SDL_AUDIODRIVER": "dummy", "LIBGL_ALWAYS_SOFTWARE": "1",
           "LP_NUM_THREADS": "2"}
    with tempfile.TemporaryDirectory(prefix="openmu-native-storm-link-") as scratch_dir:
        if args.parity:
            exe = link(args.ninja, args.candidate.resolve(), Path(scratch_dir), "candidate")
            pixel_parity(exe, args, env)
            return
        binaries = {name: link(args.ninja, build.resolve(), Path(scratch_dir), name)
                    for name, build in [("baseline", args.baseline), ("candidate", args.candidate)]}
        print(f"SortParticleDraws={args.sort}; materials={'mixed' if args.mixed else 'rgba'}", flush=True)
        with (args.output / "frames.csv").open("w", newline="") as file:
            keys = ["variant", "view", "rate", "sort", "mixed", "repeat", "driver", *METRICS,
                    "through_gl_drain_ms"]
            out = csv.DictWriter(file, keys)
            out.writeheader()
            for view in args.view:
                for rate in args.rate:
                    samples = {"baseline": [], "candidate": []}
                    drivers = set()
                    for repeat in range(args.repeats):
                        pair = ("baseline", "candidate") if repeat % 2 == 0 else ("candidate", "baseline")
                        for variant in pair:
                            tag = f"{view}-{rate}-{repeat}-{variant}"
                            driver, rows = sample(binaries[variant], rate, args.frames, view, env,
                                                  args.output / f"{tag}.log", args.sort, args.mixed)
                            drivers.add(driver)
                            samples[variant] += rows
                            for row in rows:
                                out.writerow(dict(variant=variant, view=view, rate=rate, sort=args.sort, mixed=args.mixed, repeat=repeat,
                                                  driver=driver, **row))
                    if len(drivers) != 1:
                        raise RuntimeError("baseline/candidate GL drivers differ")
                    rate_name = f"{rate} simulated FPS" if rate else "simulated VRR"
                    print(f"{view} @ {rate_name}, {len(samples['baseline'])} frames each ({drivers.pop()})",
                          flush=True)
                    for metric in (*METRICS[1:], "through_gl_drain_ms"):
                        medians = [statistics.median(row[metric] for row in samples[name])
                                   for name in ("baseline", "candidate")]
                        print(f"  median {metric}: {medians[0]:.4f} -> {medians[1]:.4f}", flush=True)
                        if metric.endswith("_ms") or metric.endswith("_bytes"):
                            means, p95s = [], []
                            for variant in ("baseline", "candidate"):
                                values = sorted(row[metric] for row in samples[variant])
                                means.append(statistics.mean(values))
                                p95s.append(values[int(0.95 * (len(values) - 1))])
                            print(f"     mean: {means[0]:.4f} -> {means[1]:.4f}; p95: {p95s[0]:.4f} -> {p95s[1]:.4f}",
                                  flush=True)


if __name__ == "__main__":
    main()
