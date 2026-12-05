"""A game-native regression: prefer the artist's Item pack, and refuse wrong versions."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import struct

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "remodel"))
import pack


def image(n: int) -> bytes:
    return (
        b"GAME"
        + struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, n, n, 32, 8)
        + bytes([35, 70, 160, 255]) * (n * n)
    )


def main(probe: Path) -> None:
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        data = root / "Data"
        unit = data / "Item" / "NewAxe.OZT"
        unit.parent.mkdir(parents=True)
        original = image(8)
        art = image(16)
        unit.write_bytes(original)
        p = data / "HDCache" / "Rebuilt-v1" / "item" / "newaxe.ozt.mhd"
        p.parent.mkdir(parents=True)

        def expect(size, *flags):
            cmd = [str(probe.resolve()), *flags, "--files", str(unit)]
            out = subprocess.run(
                cmd,
                cwd=root,
                env=dict(os.environ, SDL_VIDEODRIVER="offscreen", LIBGL_ALWAYS_SOFTWARE="1"),
                check=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
            ).stdout
            assert f"width={size} height={size} " in out and "PASS " in out, out

        expect(8)
        good = pack.record("Item/NewAxe.OZT", original, art, dimension=16)
        p.write_bytes(good)
        expect(16)
        expect(8, "--stock")
        p.write_bytes(pack.record("Item/Other.OZT", original, art, dimension=16))
        expect(8)
        broken = bytearray(good)
        broken[-1] ^= 1
        p.write_bytes(broken)
        expect(8)
        p.write_bytes(good)
        unit.write_bytes(original[:-1] + b"\x01")
        expect(8)
        unit.write_bytes(original)
        p.write_bytes(pack.record("Item/NewAxe.OZT", original, art, dimension=65536))
        expect(8)
    print("artist payload, stock toggle, path binding, source CRC, device limit and corruption fallback: PASS")


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("probe", type=Path)
    main(p.parse_args().probe)
