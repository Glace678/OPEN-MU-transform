"""Byte-for-byte native CPU/GPU framebuffer comparisons, with a non-empty output guard."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

CASES = ('opaque_cutout', 'translucent', 'additive', 'chrome4', 'metal', 'oil', 'planar_shadow',
         'tier_7_8', 'tier_9_10', 'tier_11_12', 'tier_13_15', 'flat_color', 'hidden_part',
         'scaled_attachment', 'ordered_glow_layers')


def check(probe, directory):
    modes = []
    for mode in ('gpu', 'cpu'):
        case_dir = directory / mode
        env = dict(os.environ, SDL_VIDEODRIVER='offscreen', LIBGL_ALWAYS_SOFTWARE='1')
        env.pop('OPENMU_BMD_CPU_SKINNING', None)
        if mode == 'cpu':
            env['OPENMU_BMD_CPU_SKINNING'] = '1'
        subprocess.run([str(probe), 'pixels', str(case_dir)], check=True, env=env)
        modes.append([(case_dir / f'pass{i}.rgba').read_bytes() for i in range(len(CASES))])
    unique = set()
    errors = []
    for name, gpu, cpu in zip(CASES, *modes):
        if len(gpu) != 256*256*4 or len(cpu) != len(gpu):
            raise ValueError(f'{name}: wrong framebuffer size')
        changed = sum(gpu[i:i+4] != gpu[:4] for i in range(0, len(gpu), 4))
        mismatch = sum(gpu[i:i+4] != cpu[i:i+4] for i in range(0, len(gpu), 4))
        digest = hashlib.sha256(gpu).hexdigest()
        print(f'{name}: drawn={changed}, differing={mismatch}, sha256={digest}', flush=True)
        if mismatch:
            offset = next(i for i in range(0, len(gpu), 4) if gpu[i:i+4] != cpu[i:i+4])
            x, y = (offset // 4) % 256, (offset // 4) // 256
            errors.append(f'{name}: {mismatch} mismatching pixel(s); first at ({x}, {y}), '
                          f'GPU={list(gpu[offset:offset+4])}, CPU={list(cpu[offset:offset+4])}')
        if changed < 256:
            errors.append(f'{name}: nearly empty render ({changed} drawn pixels)')
        unique.add(digest)
    if len(unique) < 10:
        errors.append('material passes collapsed to indistinguishable results')
    if errors:
        raise ValueError('\n'.join(errors))


if __name__ == '__main__':
    args = argparse.ArgumentParser()
    args.add_argument('probe', type=Path)
    args.add_argument('--keep', type=Path)
    opts = args.parse_args()
    if opts.keep:
        check(opts.probe.resolve(), opts.keep.resolve())
    else:
        with tempfile.TemporaryDirectory() as folder:
            check(opts.probe.resolve(), Path(folder))
