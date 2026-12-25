"""Add a texture-only Rebuilt-v2 batch to an already installed HD pack.

Keep the base and applied batch manifests, but only download the new ZIPs.
Run with the game closed. The ordinary package installer is unchanged.

If power is lost, keep the old directory named .rebuilt-v2-coverage-backup.
If Rebuilt-v2 is absent, restore the old name while the game is closed.
If both exist, preserve both and confirm the installed history before cleanup.
Only remove a stale lock when no installer is running.
"""
from __future__ import annotations

import argparse
from contextlib import ExitStack
import hashlib
from pathlib import Path
import shutil
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import overhaul_package as pack


def _entries(manifest: Path) -> dict:
    _, obj = pack._read_manifest(manifest)
    return {
        entry["path"][len(pack.INSTALL_PREFIX):-4]: entry
        for volume in obj["packages"] if volume["kind"] == "install"
        for entry in volume["entries"]
    }


def _current(target: Path, expected: dict) -> dict:
    found = {}
    for name, path in pack._walk(target, assets=False):
        if not name.endswith(".mhd"):
            raise ValueError(f"unexpected installed file: {name}")
        key = name[:-4]
        pack.check_asset_key(key)
        if key not in expected:
            raise ValueError(f"untracked installed overlay: {key}")
        entry = expected[key]
        if path.stat().st_size != entry["bytes"] or pack.digest_file(path) != entry["sha256"]:
            raise ValueError(f"installed overlay SHA-256/size mismatch: {key}")
        found[key] = path
    if found.keys() != expected.keys():
        raise ValueError(f"installed overlay absent: {min(expected.keys() - found.keys())}")
    return found


def _check_manifest_location(target: Path, path: Path) -> Path:
    path = pack.checked_path(path)
    if path.is_relative_to(target):
        raise ValueError("keep package manifests outside the installed overlay")
    return path


def install_batch(client: Path, history: list[Path], batch: Path, *, batch_sha256: str | None = None) -> dict:
    """Validate first; preserve stock assets and reject unmanaged overlays."""
    if not history:
        raise ValueError("base manifest is required")
    client = pack.checked_path(client, directory=True)
    data = pack.checked_path(client / "Data", directory=True)
    cache = pack.checked_path(data / "HDCache", directory=True)
    target = pack.checked_path(cache / "Rebuilt-v2", directory=True, missing=True)
    history = [_check_manifest_location(target, path) for path in history]
    batch = _check_manifest_location(target, batch)
    if len(set(history)) != len(history) or batch in history:
        raise ValueError("duplicate manifest in installed history/new batch")
    if batch_sha256 is not None and (
        not pack._sha_shape(batch_sha256) or pack.digest_file(batch) != batch_sha256
    ):
        raise ValueError("new batch manifest SHA-256 mismatch")
    expected = {}
    for p in history:
        expected.update(_entries(p))
    additions = _entries(batch)
    if any(pack.check_asset_key(key) == 0 for key in additions):
        raise ValueError("coverage batches may contain only textures")
    final = expected | additions
    if len(final) > pack.MAX_RECORDS or len({pack.portable_key(k) for k in final}) != len(final):
        raise ValueError("merged overlay exceeds route budget or has path aliases")
    # Same lock as the original package installer. A backup at this known
    # location is retained if rollback cannot run or the process is interrupted.
    lock = cache / ".rebuilt-v2-install.lock"
    backup = cache / ".rebuilt-v2-coverage-backup"
    with ExitStack() as stack:
        lf = lock.open("xb")
        stack.callback(lock.unlink)
        stack.callback(lf.close)
        if pack.file_status(backup, missing=True):
            raise FileExistsError(f"unresolved prior backup; restore or preserve it first: {backup}")
        pack.checked_path(target, directory=True)
        current = _current(target, expected)
        stage = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix=".v2-coverage-", dir=cache)))
        originals = pack.asset_index(data)

        def write(key, raw):
            dst = stage / (key + ".mhd")
            dst.parent.mkdir(parents=True, exist_ok=True)
            with dst.open("xb") as f:
                f.write(raw)
            if hashlib.sha256(raw).hexdigest() != additions[key]["sha256"]:
                raise ValueError(f"batch entry changed after manifest was inspected: {key}")

        pack._visit(batch, install_only=True, writer=write, original=originals)
        if batch_sha256 is not None and pack.digest_file(batch) != batch_sha256:
            raise ValueError("new batch manifest changed during installation")
        for key in current.keys() - additions.keys():
            dst = stage / (key + ".mhd")
            dst.parent.mkdir(parents=True, exist_ok=True)
            with current[key].open("rb") as src, dst.open("xb") as out:
                shutil.copyfileobj(src, out)
        _current(stage, final)
        target.rename(backup)
        try:
            stage.rename(target)
        except BaseException:
            # On unexpected power loss between renames the old directory still
            # exists at backup; do not automatically delete it.
            backup.rename(target)
            raise
        try:
            shutil.rmtree(backup)
        except OSError:
            # Merged tree is already verified and published. Do not claim an
            # unsuccessful install just because cleanup needs manual attention.
            cleanup_pending = str(backup)
        else:
            cleanup_pending = None
    return {
        "before": len(expected), "batch": len(additions), "after": len(final),
        "updated": len(expected.keys() & additions.keys()),
        "added": len(additions.keys() - expected.keys()), "cleanup_pending": cleanup_pending,
    }


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--client", required=True, type=Path)
    ap.add_argument("--base", required=True, type=Path)
    ap.add_argument("--applied", action="append", default=[], type=Path, help="prior batch manifest, in install order")
    ap.add_argument("--batch", required=True, type=Path)
    ap.add_argument("--batch-sha256", help="optional independently received SHA-256 of the new manifest")
    args = ap.parse_args()
    try:
        result = install_batch(args.client, [args.base, *args.applied], args.batch, batch_sha256=args.batch_sha256)
    except (OSError, ValueError, KeyError, TypeError, zipfile.BadZipFile) as err:
        ap.exit(2, f"Rebuilt-v2 coverage: {err}\n")
    print(f"Merged {result['batch']} textures: {result['added']} new, {result['updated']} replaced; "
          f"{result['after']} total overlay assets.")
    if result["cleanup_pending"]:
        print(f"Verified merge complete; previous backup needs cleanup: {result['cleanup_pending']}", file=sys.stderr)


if __name__ == "__main__":
    main()
