"""Capture identical offline scene states through two actual SDL/OpenGL client builds.

Configure both the baseline and the candidate with BUILD_TESTING=ON and
ENABLE_FRAMEBUFFER_CAPTURE_TESTS=ON. Apply only the scene-proof hook and source
to the baseline. Supply a compatible original Data directory (not included).
Requires Pillow. For headless Mesa use SDL_VIDEODRIVER=offscreen and
LIBGL_ALWAYS_SOFTWARE=1, or supply equivalent settings for your platform.
"""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageStat


SIZE_MATRIX = ((1920, 1080), (2560, 1440))
SCENES = ("login", "character", "town")
CONFIG = """[Window]
Width={width}
Height={height}
Windowed=1
[UI]
Locale=zh-CN
[Audio]
MusicVolume=0
SoundVolume=0
"""


def has_black_map_banner(frame):
    # The known Lorencia camera looks at textured terrain here. A not-yet-loaded
    # 166x90 map title must not cover it while the title layer is inactive.
    w, h = frame.size
    x, y = w // 2 - 83, round(h * 220 / 480)
    return frame.crop((x + 2, y + 2, x + 164, y + 88)).convert("RGB").getbbox() is None


def capture(exe, data, out, variant, scene, size):
    label = f"{variant}-{scene}-{size[0]}x{size[1]}"
    with tempfile.TemporaryDirectory(prefix="mu-typography-") as temp:
        work = Path(temp)
        (work / "Data").symlink_to(data, target_is_directory=True)
        cfg = work / "config.ini"
        cfg.write_text(CONFIG.format(width=size[0], height=size[1]), encoding="utf-8")
        env = dict(os.environ, MU_TYPOGRAPHY_FRAME_PROOF=scene, MU_CONFIG_FILE=str(cfg),
                   SDL_AUDIODRIVER=os.environ.get("SDL_AUDIODRIVER", "dummy"))
        run = subprocess.run([str(exe)], cwd=work, env=env, capture_output=True, timeout=180)
        error_report = work / "MuError.log"
        report = error_report.read_bytes() if error_report.exists() else b""
        (out / f"{label}.log").write_bytes(run.stdout + b"\n" + run.stderr + b"\n" + report)
        if run.returncode:
            raise RuntimeError(f"{label}: exit {run.returncode} (see capture log)")
        with Image.open(work / "frame.ppm") as frame:
            if frame.size != size or max(ImageStat.Stat(frame).stddev) < 10:
                raise AssertionError(f"{label}: empty frame or unexpected framebuffer dimensions")
            if scene == "town" and has_black_map_banner(frame):
                raise AssertionError(f"{label}: unloaded map-name overlay obscures the town")
            png = out / f"{label}.png"
            frame.save(png)
            return f"{hashlib.sha256(png.read_bytes()).hexdigest()}  {png.name}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("data", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--scene", choices=SCENES, action="append")
    parser.add_argument("--variant", choices=("baseline", "candidate"), action="append")
    parser.add_argument("--jobs", type=int, default=1, help="independent native client processes")
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    for required in ("Interface", "Logo", "World1", "World74", "World75"):
        if not (args.data / required).is_dir():
            parser.error(f"{args.data} is missing the original {required} directory")
    variants = args.variant or ("baseline", "candidate")
    for variant in variants:
        if not getattr(args, variant).is_file():
            parser.error(f"{variant} client executable does not exist")
    args.output.mkdir(parents=True, exist_ok=True)
    tasks = [(variant, scene, size) for size in SIZE_MATRIX for scene in args.scene or SCENES
             for variant in variants]

    def capture_one(task):
        variant, scene, size = task
        return capture(getattr(args, variant).resolve(), args.data.resolve(), args.output, variant, scene, size)

    with ThreadPoolExecutor(max_workers=args.jobs) as executor:
        for checksum in executor.map(capture_one, tasks):
            print(checksum, flush=True)


if __name__ == "__main__":
    main()
