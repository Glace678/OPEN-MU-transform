"""Run the production inventory/drag framebuffer proof without connecting to a server.

Configure Main with BUILD_TESTING=ON and ENABLE_FRAMEBUFFER_CAPTURE_TESTS=ON.
Point this script to a compatible original Data tree with Interface and Item.
Only the two fixture item sizes are seeded; original meshes and textures are used.
"""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile


SIZES = ((800, 600), (1280, 720), (1920, 1080), (2560, 1440), (3840, 2160), (3440, 1440))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path)
    parser.add_argument("data", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    client = args.client.resolve(strict=True)
    data = args.data.resolve(strict=True)
    if not (data / "Item").is_dir() or not (data / "Interface").is_dir():
        parser.error("data must contain Item and Interface")
    if args.output:
        args.output.mkdir(parents=True, exist_ok=True)
    for w, h in SIZES:
        with tempfile.TemporaryDirectory(prefix="mu-inventory-") as tmp:
            work = Path(tmp)
            (work / "Data").symlink_to(data, target_is_directory=True)
            config = work / "config.ini"
            config.write_text(f"[Window]\nWidth={w}\nHeight={h}\nWindowed=1\n[UI]\nLocale=zh-CN\n"
                              "[Audio]\nMusicVolume=0\nSoundVolume=0\n", encoding="utf-8")
            environment = dict(os.environ, MU_INVENTORY_FRAME_PROOF="1", MU_CONFIG_FILE=str(config))
            environment.setdefault("SDL_VIDEODRIVER", "offscreen")
            environment.setdefault("SDL_AUDIODRIVER", "dummy")
            environment.setdefault("LIBGL_ALWAYS_SOFTWARE", "1")
            environment.setdefault("LP_NUM_THREADS", "2")
            run = subprocess.run([client], cwd=work, env=environment, check=False, capture_output=True, timeout=180)
            if run.returncode:
                raise RuntimeError(f"{w}×{h}: exit {run.returncode}: {run.stderr.decode(errors='replace')[-2000:]}")
            path = work / "inventory.ppm"
            frame = path.read_bytes()
            header = f"P6\n{w} {h}\n255\n".encode()
            if not frame.startswith(header) or len(frame) != len(header) + w * h * 3:
                raise AssertionError(f"{w}×{h}: invalid framebuffer")
            if args.output:
                (args.output / f"inventory-{w}x{h}.ppm").write_bytes(frame)
            print(run.stderr.decode(errors="replace").strip(), flush=True)


if __name__ == "__main__":
    main()
