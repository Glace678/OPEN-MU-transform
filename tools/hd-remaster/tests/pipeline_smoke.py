#!/usr/bin/env python3
"""Opt-in end-to-end smoke through real native loaders and real CPU Blender.

Only byte-format/geometry fixtures are generated. The temporary atlas is test
instrumentation; none of these files or results represents original game art.
Requires a Blender 4.3.2 binary, Pillow/NumPy and a built mu_hd_asset_probe.
"""

from __future__ import annotations
import argparse
from dataclasses import replace
import hashlib
from io import BytesIO
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from PIL import Image

HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE))
import bmd


def field(text: bytes) -> bytes:
    assert len(text) <= 32
    return text.ljust(32, b'\0')


def format_fixture(version: int, texture: bytes, y: float = 0, *, external: bool = False) -> bytes:
    """One curved rigid patch plus one face crossing a genuine animated joint."""
    point = [(0, 0, 0), (2, 0, 0), (2, 2, 0.2), (0, 2, 0), (0, 1, 2)]
    nodes = [0, 0, 0, 0, 1]
    vectors = [(0.15, 0.12, 0.98), (-0.2, 0, 0.98), (-0.15, -0.12, 0.98), (0, -0.2, 0.98), (0, 0, 1)]
    uv = [(0, 0), (1, 0), (1, 1), (0, 1), (0.2, 0.6)]
    face = [(0, 1, 2), (0, 2, 3), (0, 3, 4)]
    mesh = bmd.Mesh(
        [bmd.Vertex(node, (x, yy + y, z)) for node, (x, yy, z) in zip(nodes, point)],
        [bmd.Normal(n, v, i) for i, (n, v) in enumerate(zip(nodes, vectors))],
        uv,
        [bmd.Face(t, t, t) for t in face],
        0,
        field(texture),
    )
    tail = struct.pack('<hB', 2, 0)
    motions = [
        (b'fixture_root', -1, [0.0] * 12),
        (b'fixture_joint', 0, [0.0] * 11 + [0.72]),
    ]
    for name, parent, track in motions:
        tail += struct.pack('<B32sh12f', 0, field(name), parent, *track)
    baked = b'BMD\x0a' + bmd.MODEL_HEAD.pack(field(b'abi_fixture'), 0, 2, 1) + tail
    header = bmd.decode(baked)
    if external:
        header = replace(header, bones=(), actions=(), skeleton_bytes=memoryview(b''))
    return bmd.encode(replace(header, version=version, meshes=[mesh]))


def textures(directory: Path) -> None:
    rgb = Image.new('RGB', (16, 16))
    rgb.putdata([(x * 9, y * 11, (x + y) * 6) for y in range(16) for x in range(16)])
    stream = BytesIO()
    rgb.save(stream, 'JPEG', quality=95, subsampling=0)
    (directory / 'fixture-rgb.ozj').write_bytes(bytes(24) + stream.getvalue())
    rgba = bytearray()
    for y in range(16):
        for x in range(16):
            rgba.extend([60, 135, 230, min(x, y, 15 - x, 15 - y) * 36])
    tga = struct.pack('<BBBHHBHHHHBB', 0, 0, 2, 0, 0, 0, 0, 0, 16, 16, 32, 8)
    (directory / 'fixture-rgba.ozt').write_bytes(bytes(4) + tga + rgba)


def populate(root: Path) -> dict:
    for category in ('Player', 'NPC', 'Monster'):
        (root / category).mkdir(parents=True)
        textures(root / category)
    (root / 'Player/Player.bmd').write_bytes(format_fixture(0xA, b'fixture-rgb.jpg'))
    manifest = {'samples': []}
    for i in range(3):
        parts = {}
        for j, part in enumerate(('helm', 'armor', 'pant', 'glove', 'boot')):
            relative = f'Player/{part.title()}Class{i + 1:02}.bmd'
            # Class aliases exercise mandatory external palette detection.
            tex = b'fixture-rgba.tga' if j % 2 else b'fixture-rgb.jpg'
            (root / relative).write_bytes(format_fixture(0xC, tex, j * 2.1, external=True))
            parts[part] = relative
        manifest['samples'].append(
            {
                'id': f'fixture-assembly-{i}',
                'kind': 'player',
                'sex': 'male' if i < 2 else 'female',
                'skeleton': 'Player/Player.bmd',
                'parts': parts,
                'rest': [0, 0],
                'motion': [0, 1],
            }
        )
    for category, length in [('NPC', 3), ('Monster', 5)]:
        for i in range(length):
            relative = f'{category}/fixture-{category.lower()}-{i}.bmd'
            tex = b'fixture-rgba.tga' if i % 2 else b'fixture-rgb.jpg'
            (root / relative).write_bytes(format_fixture(0xA if i % 2 else 0xC, tex))
            item = {
                'id': f'fixture-{category.lower()}-{i}',
                'kind': category.lower(),
                'model': relative,
                'rest': [0, 0],
                'motion': [0, 1],
            }
            if category == 'Monster' and i == length - 1:
                item['boss'] = True
            manifest['samples'].append(item)
    (root / 'NPC/ABI-fixture-companion.txt').write_text('ABI fixture; not original game art.\n')
    return manifest


def hashes(root: Path) -> dict[str, str]:
    return {
        p.relative_to(root).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
        for p in root.rglob('*')
        if p.is_file()
    }


def verify_images(folder: Path, expected: dict) -> None:
    records = json.loads((folder / 'comparison.json').read_text())
    assert len(records) == expected
    for item in records:
        assert {row['view'] for row in item['files']} == {
            'rest/textured',
            'rest/wire',
            'motion/textured',
            'motion/wire',
        }
        assert {row['keyframe'] for row in item['files']} == {0, 1}
        assert item['triangles'][1] > item['triangles'][0]
        contents = {}
        for row in item['files']:
            content = (folder / row['file']).read_bytes()
            contents[row['view']] = hashlib.sha256(content).digest()
            with Image.open(folder / row['file']) as image:
                assert image.size == (1920, 1080)
                image.verify()
        assert contents['motion/textured'] != contents['rest/textured']
        assert contents['motion/wire'] != contents['rest/wire']


def smoke(work: Path, args: argparse.Namespace) -> None:
    source, out = work / 'ABI_FIXTURE_DATA', work / 'ABI_FIXTURE_OUTPUT'
    manifest = populate(source)
    roster = work / 'abi-fixture-roster.json'
    roster.write_text(json.dumps(manifest))
    before = hashes(source)
    cmd = [
        sys.executable,
        str(HERE / 'remaster.py'),
        'run',
        '--data',
        str(source),
        '--out',
        str(out),
        '--probe',
        str(args.probe),
        '--manifest',
        str(roster),
        '--jobs',
        '2',
        '--blender',
        args.blender,
    ]
    subprocess.run(cmd + (['--pilot-only'] if args.pilot_only else []), check=True)
    assert hashes(source) == before == hashes(out / 'Original')
    assert before == json.loads((out / 'original-sha256.json').read_text())
    verify_images(out / 'pilot-review', 1)
    status = json.loads((out / 'status.json').read_text())
    assert status['status'] == ('verified-pilot-only' if args.pilot_only else 'verified')
    if not args.pilot_only:
        verify_images(out / 'comparisons', len(manifest['samples']))
        after = hashes(out / 'Data')
        assert after == json.loads((out / 'output-sha256.json').read_text())
        assert set(after) == set(before)
        assert before['NPC/ABI-fixture-companion.txt'] == after['NPC/ABI-fixture-companion.txt']
        statistics = json.loads((out / 'assets.json').read_text())
        assert len(statistics['assets']) == len(after) - 1
        assert len(list((out / 'work').glob('remaining-geometry-result-*.json'))) == 2
    print('ABI fixture smoke verified. No original game assets exercised.')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--probe', type=Path, required=True)
    p.add_argument('--blender', default='blender')
    p.add_argument('--keep', type=Path, help='use dedicated fresh directory and retain fixture logs')
    p.add_argument('--pilot-only', action='store_true')
    args = p.parse_args()
    args.probe = args.probe.resolve(strict=True)
    if args.keep:
        work = args.keep.resolve()
        work.mkdir()
        smoke(work, args)
    else:
        with tempfile.TemporaryDirectory(prefix='hd-abi-fixture-') as work:
            smoke(Path(work), args)
