"""Capture deterministic in-game framebuffer evidence for existing Data assets.
Entry: main runs the independently linked scene proof from link_linux.py.
Each capture uses a private config, software GL, and a read-only Data symlink.
The paired PNGs must share a binary and renderer; dimensions are physical pixels.
A stock-repeat run establishes raster variance before comparing the overlay.
"""

import argparse
from concurrent.futures import ThreadPoolExecutor
from collections.abc import Sequence
import hashlib, json, os, subprocess, tempfile
from pathlib import Path
from PIL import Image, ImageChops, ImageStat

SCENES = (
    'login',
    'character',
    'town',
    'noria',
    'devias',
    'lorencia-skill',
    'dungeon',
    'losttower',
    'atlans',
    'tarkan',
)
EXTRA_SCENES = ('devias-icequeen', 'lorencia-inventory')
SIZES = ((1920, 1080), (2560, 1440))


def digest(path: Path) -> str:
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main() -> None:
    cli = argparse.ArgumentParser()
    cli.add_argument('data', type=Path)
    cli.add_argument('out', type=Path)
    cli.add_argument('--baseline-repeat', action='store_true')
    cli.add_argument('--repeat-against', type=Path)
    cli.add_argument('--scene', action='append', choices=SCENES + EXTRA_SCENES)
    cli.add_argument('--exe', type=Path, default=Path(__file__).parent / 'Main-scene-proof')
    a = cli.parse_args()
    a.out.mkdir(parents=True, exist_ok=False)
    fingerprint = digest(a.exe)
    modes = ('stock', 'stock-repeat') if (a.baseline_repeat or a.repeat_against) else ('stock', 'overlay')
    data = a.data.resolve()
    if not (a.baseline_repeat or a.repeat_against) and not (data / 'HDCache' / 'Rebuilt-v2').is_dir():
        raise ValueError('missing installed Rebuilt-v2 overlay')

    errors = []
    captures: dict[_CaptureKey, _Capture] = {}
    scenes = a.scene or SCENES
    planned_modes = modes
    if a.repeat_against:
        baseline = json.loads((a.repeat_against / 'scene-frames.json').read_text())
        if baseline["binary_sha256"] != fingerprint:
            raise ValueError('baseline binary changed')
        for row in baseline["capture_pairs"]:
            p = a.repeat_against / row["stock"]
            assert digest(p) == row["stock_sha256"]
            captures[(row["id"], (row["width"], row["height"]), "stock")] = (p, row["gl_renderer"])
        planned_modes = ("stock-repeat",)
    with ThreadPoolExecutor(3) as pool:
        tasks = [
            ((s, z, m), pool.submit(_capture_frame, a.exe, data, a.out, (s, z, m)))
            for s in scenes
            for z in SIZES
            for m in planned_modes
        ]
        for item, f in tasks:
            try:
                name, p, renderer = f.result()
                captures[item] = (p, renderer)
                print('native scene', name, digest(p), flush=True)
            except Exception as e:
                errors.append({'case': item, 'error': str(e)})
                print('FAILED', item, e, flush=True)
    pairs = _compare_pairs(captures, scenes, modes)
    assert fingerprint == digest(a.exe)
    report = dict(
        scope='actual MuMain local scene renderers; deterministic startup with real map assets, no real multiplayer combat or server session',
        stock_repeat=bool(a.baseline_repeat or a.repeat_against),
        binary_sha256=fingerprint,
        capture_pairs=pairs,
        errors=errors,
    )
    (a.out / 'scene-frames.json').write_text(json.dumps(report, indent=2) + '\n')
    if errors:
        raise SystemExit(1)


_CaptureKey = tuple[str, tuple[int, int], str]
_Capture = tuple[Path, str | None]


def _capture_frame(
    executable: Path,
    data: Path,
    output: Path,
    item: _CaptureKey,
) -> tuple[str, Path, str | None]:
    scene, size, mode = item
    label = f'{scene}-{size[0]}x{size[1]}-{mode}'
    with tempfile.TemporaryDirectory(prefix='mu-hd-world-') as td:
        work = Path(td)
        (work / 'Data').symlink_to(data, target_is_directory=True)
        cfg = work / 'config.ini'
        hd = int(mode == 'overlay')
        cfg.write_text(
            f'[Window]\nWidth={size[0]}\nHeight={size[1]}\nWindowed=1\n'
            '[UI]\nLocale=zh-CN\n'
            '[Audio]\nMusicVolume=0\nSoundVolume=0\n'
            f'[Render]\nHDRemaster={hd}\nHDRemasterPrewarm=0\n',
            encoding='utf-8',
        )
        env = dict(
            os.environ,
            MU_HD_WORLD_FRAME_PROOF=scene,
            MU_HD_WORLD_FRAME_MODE='overlay' if hd else 'stock',
            MU_CONFIG_FILE=str(cfg),
            SDL_AUDIODRIVER='dummy',
            SDL_VIDEODRIVER='offscreen',
            LIBGL_ALWAYS_SOFTWARE='1',
            LP_NUM_THREADS='2',
        )
        q = subprocess.run([str(executable)], cwd=work, env=env, capture_output=True, timeout=130)
        log = q.stdout + b'\n' + q.stderr
        (output / (label + '.log')).write_bytes(log)
        if q.returncode:
            raise ValueError(f'{label}: exit {q.returncode}')
        renderer = next(
            (
                s.removeprefix('HD_SCENE_GL ')
                for s in log.decode(errors='replace').splitlines()
                if s.startswith('HD_SCENE_GL ')
            ),
            None,
        )
        with Image.open(work / 'frame.ppm') as im:
            if im.size != size or max(ImageStat.Stat(im).stddev) < 10:
                raise ValueError(f'{label}: empty or wrong size')
            png = output / (label + '.png')
            im.save(png, 'PNG', compress_level=3)
            return (label, png, renderer)


def _compare_pairs(
    captures: dict[_CaptureKey, _Capture],
    scenes: Sequence[str],
    modes: Sequence[str],
) -> list[dict]:
    pairs = []
    for s in scenes:
        for z in SIZES:
            stage = [captures.get((s, z, m)) for m in modes]
            if not all(stage):
                continue
            (first, renderer), (second, renderer2) = stage
            assert renderer == renderer2
            with Image.open(first) as x, Image.open(second) as y:
                delta = ImageChops.difference(x.convert('RGB'), y.convert('RGB'))
                metrics = ImageStat.Stat(delta).mean
                red, green, blue = delta.split()
                union = ImageChops.lighter(red, ImageChops.lighter(green, blue))
                pixels = z[0] * z[1] - union.histogram()[0]
            pairs.append(
                dict(
                    id=s,
                    width=z[0],
                    height=z[1],
                    gl_renderer=renderer,
                    stock=first.name,
                    after=second.name,
                    stock_sha256=digest(first),
                    after_sha256=digest(second),
                    different_pixels=pixels,
                    rgb_mae=sum(metrics) / 3,
                )
            )
    return pairs


if __name__ == '__main__':
    main()
