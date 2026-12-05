"""Smoke the production BMD and texture loaders with copyright-free test bytes.

These intentionally tiny fixtures prove format compatibility and texture size
limits, not the fidelity or completeness of any remastered game asset.
"""
from __future__ import annotations

from pathlib import Path
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile


def jpeg_segment(marker: int, payload: bytes) -> bytes:
    return bytes((255, marker)) + struct.pack(">H", len(payload) + 2) + payload


def ozj(width: int, height: int) -> bytes:
    """Three-component baseline JPEG, constant neutral image, 4:4:4."""
    quantizer = jpeg_segment(0xDB, bytes(1) + bytes([1] * 64))
    frame = jpeg_segment(0xC0, struct.pack(">BHHB", 8, height, width, 3)
                         + bytes((1, 0x11, 0, 2, 0x11, 0, 3, 0x11, 0)))
    # One length-1 code per table. DC=0 category and AC=EOB, hence two
    # zero bits per channel in each 8x8 MCU.
    huff = bytes((1,)) + bytes(16)
    tables = jpeg_segment(0xC4, bytes((0,)) + huff + bytes((0x10,)) + huff)
    scan = jpeg_segment(0xDA, bytes((3, 1, 0, 2, 0, 3, 0, 0, 63, 0)))
    bits = 6 * ((width + 7) // 8) * ((height + 7) // 8)
    data = bytes(bits // 8)
    if bits % 8:
        data += bytes(((1 << (8 - bits % 8)) - 1,))
    return bytes(24) + b"\xff\xd8" + quantizer + frame + tables + scan + data + b"\xff\xd9"


def ozt(width: int, height: int) -> bytes:
    header = bytes((0, 0, 2)) + bytes(9) + struct.pack("<HHBB", width, height, 32, 8)
    return header[:4] + header + bytes((12, 54, 208, 127)) * (width * height)


def bmd(version: int, bad_index: bool = False) -> bytes:
    points = ((0, 0, 0), (1, 0, 0), (0, 1, 0))
    payload = b"fixture.smd".ljust(32, b"\0") + struct.pack("<8h", 1, 1, 1, 3, 3, 3, 1, 0)
    payload += b"".join(struct.pack("<h2x3f", 0, *p) for p in points)
    payload += b"".join(struct.pack("<h2x3fh2x", 0, 0, 0, 1, i) for i in range(3))
    payload += struct.pack("<6f", 0, 0, 1, 0, 0, 1)
    payload += struct.pack("<Bx12h", 3, 3 if bad_index else 0, 1, 2, 0,
                           0, 1, 2, 0, 0, 1, 2, 0).ljust(64, b"\0")
    payload += b"sample.jpg".ljust(32, b"\0")
    payload += struct.pack("<hBB", 1, 0, 0)
    payload += b"fixture_bone".ljust(32, b"\0") + struct.pack("<h6f", -1, *([0] * 6))
    header = b"BMD" + bytes((version,))
    if version == 0x0A:
        return header + payload
    key = bytes.fromhex("D1 73 52 F6 D2 9A CB 27 3E AF 59 31 37 B3 E7 A2")
    carry = 0x5E
    encrypted = bytearray()
    for i, value in enumerate(payload):
        ciphertext = ((value + carry) & 255) ^ key[i % len(key)]
        encrypted.append(ciphertext)
        carry = (ciphertext + 0x3D) & 255
    return header + struct.pack("<i", len(encrypted)) + encrypted


def check(probe: Path, expected: int, *args: Path | str, config: Path | None = None) -> str:
    env = os.environ.copy()
    if config is not None:
        env["MU_CONFIG_FILE"] = str(config)
    result = subprocess.run([str(probe), *map(str, args)], text=True, env=env,
                            capture_output=True, check=False, timeout=60)
    print(result.stdout, end="")
    print(result.stderr, end="", file=sys.stderr)
    if result.returncode != expected:
        raise SystemExit(f"expected exit {expected}, got {result.returncode}: {args}")
    return result.stdout


def runtime_test(probe: Path, work: Path) -> None:
    # No explicit HD settings in the first process: this proves the actual
    # default with the real production loader and a fresh on-disk cache.
    data = work / "DaTa"
    player = data / "pLaYeR"
    npc = data / "nPc"
    ui = data / "Interface"
    for category in (player, npc, ui):
        category.mkdir(parents=True)

    model = npc / "Mesh.BmD"
    model.write_bytes(bmd(0x0C))
    player_tex = player / "Remaster.OzJ"
    npc_tex = npc / "渲染.OzT"
    ui_tex = ui / "NoRemaster.OzT"
    ui_rgb = ui / "NoRemaster.OzJ"
    textures = ((player_tex, ozj(16, 16)), (npc_tex, ozt(32, 16)),
                (ui_tex, ozt(16, 16)), (ui_rgb, ozj(8, 16)))
    for path, content in textures:
        path.write_bytes(content)

    missing_config = work / "不存在.ini"
    # Pass a canonical name that does not exist verbatim; production case
    # resolution must still find the same asset and therefore the same cache.
    player_alias = str(data) + r"\player\remaster.ozj"
    for state, path in (("cold", player_tex), ("warm", player_alias)):
        output = check(probe, 0, "--assert-cache", state, "--files", path, npc_tex, ui_tex, ui_rgb, model,
                       config=missing_config)
        assert "width=64 height=64 mip=32 trilinear=1 logical=16x16" in output, output
        assert "width=128 height=64 mip=64 trilinear=1 logical=32x16" in output, output
        assert "width=16 height=16 mip=0 trilinear=0 logical=16x16" in output, output
        assert "width=8 height=16 mip=0 trilinear=0 logical=8x16" in output, output
        assert "hd=1" in output, output
        match = re.search(r"meshes=1 triangles=(\d+)", output)
        assert match and int(match.group(1)) > 1, output

    disabled = work / "关闭.ini"
    disabled.write_text("[Render]\nHDRemaster=0\n")
    output = check(probe, 0, "--assert-cache", "off", "--files", player_tex, npc_tex, model, config=disabled)
    assert "width=16 height=16 mip=0 trilinear=0" in output, output
    assert "width=32 height=16 mip=0 trilinear=0" in output, output
    assert "hd=0" in output and "meshes=1 triangles=1" in output, output

    scaled = work / "scale.ini"
    scaled.write_text("[Render]\nHDRemasterTextureScale=2\n")
    output = check(probe, 0, "--assert-cache", "cold", "--files", player_tex, config=scaled)
    assert "width=32 height=32 mip=16 trilinear=1 logical=16x16" in output, output

    cache_dir = data / "HDCache"
    shutil.rmtree(cache_dir)
    output = check(probe, 0, "--assert-cache", "cold", "--prewarm-test", data, "3", config=missing_config)
    assert "builds=3 writes=3" in output, output
    check(probe, 0, "--assert-cache", "warm", "--files", player_tex, npc_tex, model, config=missing_config)

    for path, original in textures:
        assert path.read_bytes() == original, path
    assert model.read_bytes() == bmd(0x0C)


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: contract_test.py /path/to/mu_hd_asset_probe")
    probe = Path(sys.argv[1]).resolve(strict=True)
    os.environ.setdefault("SDL_VIDEODRIVER", "offscreen")
    with tempfile.TemporaryDirectory(prefix="mu-hd-contract-") as work:
        root = Path(work)
        cases = (
            ("Player/Player.BmD", bmd(0x0A)),
            ("Player/Sample.OzJ", ozj(4096, 4096)),
            ("Monster/Fixture.Bmd", bmd(0x0C)),
            ("Monster/Sample.OzT", ozt(2048, 2048)),
            ("NPC/样本.Fixture.Bmd", bmd(0x0A)),
            ("NPC/贴图.Sample.OzT", ozt(4096, 4096)),
        )
        for filename, content in cases:
            path = root / filename
            path.parent.mkdir(exist_ok=True)
            path.write_bytes(content)
        check(probe, 0, "--stock", root)

        for name, content in (
            ("Oversized.OZT", ozt(4097, 1)),
            ("Oversized.OZJ", ozj(4097, 1)),
            ("Truncated.OZT", ozt(32, 32)[:-8]),
            ("Truncated.OZJ", ozj(16, 16)[:30]),
            ("Truncated.BMD", bmd(0x0C)[:-1]),
            ("InvalidIndex.BMD", bmd(0x0A, bad_index=True)),
        ):
            path = root / name
            path.write_bytes(content)
            check(probe, 1, "--stock", "--files", path)

        runtime_test(probe, root)


if __name__ == "__main__":
    main()
