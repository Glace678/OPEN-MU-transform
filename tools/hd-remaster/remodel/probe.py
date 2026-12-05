"""Assert each emitted model and texture is loaded by the actual game decoders, not by a replica."""

import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


def run(probe: Path, run_dir: Path, source: Path, log: Path, overlay: bool = False) -> dict[str, object]:
    tree = run_dir / "Data"
    if not (run_dir / "complete.json").is_file():
        raise ValueError("incomplete production run")
    rows = {}
    for p in sorted(run_dir.glob("mesh-*.jsonl")):
        for line in p.read_text().splitlines():
            r = json.loads(line)
            rows[r["path"]] = ("tris", r["result"])
    for line in (run_dir / "textures.jsonl").read_text().splitlines():
        r = json.loads(line)
        rows[r["path"]] = ("tex", tuple(1 << (d - 1).bit_length() for d in r["result_size"]))
    root = source.resolve() if overlay else tree.resolve()
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", LIBGL_ALWAYS_SOFTWARE="1")
    prefix = [] if overlay else ["--stock"]
    errors = []
    success = 0
    all_files = sorted(rows, key=str.casefold)
    with tempfile.TemporaryDirectory(prefix="real-bmd-open2-") as tmp, log.open("w", encoding="utf8") as f:
        for start in range(0, len(all_files), 48):
            keys = all_files[start : start + 48]
            args = [str(probe.resolve()), *prefix, "--files", *(str(root / k) for k in keys)]
            p = subprocess.run(
                args,
                env=env,
                cwd=tmp,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                encoding="utf-8",
                errors="replace",
            )
            lines = p.stdout.splitlines()
            count = 0
            for line in lines:
                m = re.search(r"(PASS|FAIL) (.+)$", line)
                if not m:
                    continue
                path_text = m[2].strip('"')
                norm = os.path.relpath(path_text, root).replace(os.sep, "/")
                if norm not in keys:
                    continue
                expected = rows[norm]
                count += 1
                reason = ""
                if m[1] != "PASS":
                    reason = "loader failed"
                elif expected[0] == "tris":
                    t = re.search(r"triangles=(\d+)", line)
                    if not t or int(t[1]) != expected[1]:
                        reason = "different geometry (possible fallback)"
                else:
                    t = re.search(r"width=(\d+) height=(\d+)", line)
                    if not t or tuple(map(int, t.groups())) != expected[1]:
                        reason = "different texture (possible fallback)"
                if reason:
                    errors.append([norm, reason, expected, line.replace(str(root), "Data")])
                else:
                    success += 1
                f.write(line.replace(str(root), "Data") + "\n")
            if p.returncode or count != len(keys):
                errors.append(
                    {
                        "batch_start": start,
                        "returncode": p.returncode,
                        "reported": count,
                        "expected": len(keys),
                        "diagnostic": [line.replace(str(root), "Data") for line in lines if "PASS " not in line][
                            -16:
                        ],
                    }
                )
            f.flush()
    result = {
        "mode": "installed-overlay" if overlay else "baked-stock",
        "assets_expected": len(all_files),
        "passed": success,
        "errors": errors,
    }
    log.with_suffix(".json").write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n")
    if errors:
        raise ValueError(f"{len(errors)} native checks failed, see {log.with_suffix('.json')}")
    return result


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    for n in ("probe", "run", "source", "log"):
        ap.add_argument("--" + n, type=Path, required=True)
    ap.add_argument("--overlay", action="store_true")
    a = ap.parse_args()
    print(run(a.probe, a.run, a.source, a.log, a.overlay))
