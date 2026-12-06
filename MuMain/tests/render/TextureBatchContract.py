"""Generate copyright-free textures and compare ordered real-GL runs, including GPU-completed wall time."""
import argparse
import hashlib
import os
from pathlib import Path
import random
import statistics
import subprocess
import tempfile


def build_fixture(directory, count, dimension, benchmark):
    # The small CTest path is stdlib-only; benchmark uses Pillow to encode seeded, high-entropy synthetic JPEGs.
    import importlib.util
    helper = Path(__file__).resolve().parents[2] / "tools" / "HdAssetProbe" / "contract_test.py"
    spec = importlib.util.spec_from_file_location("reference_formats", helper)
    formats = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(formats)
    for i in range(count):
        if i % 4 == 3:
            value = formats.ozt(dimension, dimension)
            filename = f"tile{i}.OZT"
        elif not benchmark:
            value = formats.ozj(dimension, dimension)
            filename = f"tile{i}.OZJ"
        else:
            from PIL import Image
            from io import BytesIO
            pixels = random.Random(0x515500 + i).randbytes(dimension * dimension * 3)
            encoded = BytesIO()
            Image.frombytes("RGB", (dimension, dimension), pixels).save(encoded, "JPEG", quality=91, subsampling=0)
            value = bytes(24) + encoded.getvalue()
            filename = f"tile{i}.OZJ"
        (directory / filename).write_bytes(value)
    (directory / "mutable.OZT").write_bytes(formats.ozt(32, 32))
    (directory / "modelhair.OZT").write_bytes(formats.ozt(256, 256))


def run(executable, path, count, dimension, workers):
    report = path / "result.txt"
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", LIBGL_ALWAYS_SOFTWARE="1")
    cmd = [str(executable), str(path), str(count), str(dimension), str(workers), str(report)]
    proc = subprocess.run(cmd, env=env, capture_output=True)
    if proc.returncode:
        detail = report.read_text() if report.exists() else proc.stderr.decode(errors="replace")
        raise RuntimeError(f"{executable.name}: {detail}")
    fields, order = report.read_text().splitlines()
    ms, static_bytes, mutable_bytes, checksum = fields.split()
    return float(ms), int(static_bytes), int(mutable_bytes), checksum, order.strip()


def main():
    parser = argparse.ArgumentParser(__doc__)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--reference", type=Path)
    parser.add_argument("--benchmark", action="store_true")
    parser.add_argument("--repetitions", type=int, default=5)
    args = parser.parse_args()
    count, dimension = (64, 1024) if args.benchmark else (8, 64)
    repeats = args.repetitions if args.benchmark else 1
    modes = [("serial", args.candidate.resolve(), 1), ("parallel", args.candidate.resolve(), 4)]
    if not args.benchmark:
        modes.append(("auto", args.candidate.resolve(), 0))
    if args.reference:
        modes.insert(0, ("baseline", args.reference.resolve(), 1))
    times = {label: [] for label, _, _ in modes}
    images = None
    with tempfile.TemporaryDirectory(prefix="mu-texture-batch-") as tmp:
        path = Path(tmp)
        build_fixture(path, count, dimension, args.benchmark)
        for n in range(repeats):
            for label, exe, workers in (modes if n % 2 == 0 else reversed(modes)):
                ms, resident, mutable, checksum, ids = run(exe, path, count, dimension, workers)
                expected = count * dimension ** 2 * 4 if label == "baseline" else 0
                assert (resident, mutable) == (expected, 8192), (resident, mutable)
                if images is not None and images != (checksum, ids):
                    raise RuntimeError("GPU pixels or upload order changed")
                images = checksum, ids
                times[label].append(ms)
                print(f"{label} run={n+1} ms={ms:.3f} static_rgba={resident} mutable_rgba={mutable}", flush=True)
    for label, data in times.items():
        print(f"{label}: median {statistics.median(data):.3f} ms")
    reference = "baseline" if args.reference else "serial"
    print(f"{reference}/parallel: {statistics.median(times[reference])/statistics.median(times['parallel']):.3f}x")
    print(f"RGBA checksum={images[0]} upload-order SHA256={hashlib.sha256(images[1].encode()).hexdigest()}")


if __name__ == "__main__":
    main()
