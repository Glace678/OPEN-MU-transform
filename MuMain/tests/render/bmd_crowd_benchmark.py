"""Alternate the real, separately built main/PR probes and retain every frame sample."""
import argparse
import csv
import json
import math
import os
from pathlib import Path
from statistics import median
import subprocess


def run(baseline, candidate, output, frames, rounds):
    samples = {mode: [] for mode in ('main_gpu', 'pr_gpu', 'pr_cpu')}
    annotated = []
    for round_num in range(rounds):
        order = list(samples)
        order = order[round_num % 3:] + order[:round_num % 3]
        for mode in order:
            folder = output / str(round_num + 1) / mode
            env = dict(os.environ, SDL_VIDEODRIVER='offscreen', LIBGL_ALWAYS_SOFTWARE='1')
            env.pop('OPENMU_BMD_CPU_SKINNING', None)
            if mode == 'pr_cpu':
                env['OPENMU_BMD_CPU_SKINNING'] = '1'
            subprocess.run([str(baseline if mode == 'main_gpu' else candidate), 'bench', str(folder), str(frames)],
                           env=env, check=True)
            with (folder / 'frames.csv').open() as f:
                rows = list(csv.DictReader(f))
            if len(rows) != frames or min(int(row['draw_calls']) for row in rows) == 0:
                raise ValueError(f'{mode}: missing or empty frames')
            samples[mode].extend(rows)
            annotated.extend(dict(round=round_num+1, variant=mode, frame=i, **row)
                             for i, row in enumerate(rows, 1))
    with (output / 'frames.csv').open('w', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=list(annotated[0]), lineterminator='\n')
        writer.writeheader()
        writer.writerows(annotated)
    report = {}
    for mode, batch in samples.items():
        report[mode] = {}
        for key in batch[0]:
            vals = sorted(float(row[key]) for row in batch)
            report[mode][key] = {'median': median(vals), 'p95': vals[math.ceil(len(vals)*.95)-1], 'max': max(vals)}
    if report['pr_gpu']['cpp_new_calls']['max'] != 0 or report['pr_gpu']['draw_calls']['median'] >= report['main_gpu']['draw_calls']['median']:
        raise ValueError('steady-state allocation or draw-call regression')
    text = json.dumps(report, indent=2)
    (output / 'summary.json').write_text(text+'\n'); print(text)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('main_probe', type=Path); parser.add_argument('pr_probe', type=Path)
    parser.add_argument('output', type=Path);parser.add_argument('--frames', type=int, default=40)
    parser.add_argument('--rounds', type=int, default=3)
    opt = parser.parse_args()
    run(opt.main_probe.resolve(), opt.pr_probe.resolve(), opt.output.resolve(), opt.frames, opt.rounds)
