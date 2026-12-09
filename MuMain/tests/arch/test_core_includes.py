"""Prove the architecture check rejects the previous runtime dependency even if someone edits the baseline."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


def verify(root):
    arch = root / "tests/arch"
    core = root / "src/source/Core/Input"
    ui = root / "src/source/UI/Legacy"
    for directory in (arch, core, ui):
        directory.mkdir(parents=True)
    guard = arch / "check_includes.py"
    shutil.copyfile(Path(__file__).with_name(guard.name), guard)
    baseline = arch / "core_includes_baseline.txt"
    baseline.write_text("")
    (ui / "Example.h").touch()
    source = core / "Example.cpp"
    for spelling in ('"UI/Legacy/Example.h"', '<UI/Legacy/Example.h>', '"../../UI/Legacy/Example.h"',
                     '"Core/../UI/Legacy/Example.h"', '"Example.h"'):
        source.write_text(f"#include {spelling}\n")
        outcome = subprocess.run([sys.executable, guard], text=True, capture_output=True)
        assert outcome.returncode == 1 and "NEW VIOLATION" in outcome.stdout, (spelling, outcome)
    baseline.write_text("src/source/Core/Input/Example.cpp:UI/Legacy/Example.h\n")
    outcome = subprocess.run([sys.executable, guard], text=True, capture_output=True)
    assert outcome.returncode == 1 and "only the two" in outcome.stdout, outcome
    baseline.write_text("")
    (core / "Example.h").touch()  # An actual sibling header takes precedence over the basename alias.
    subprocess.run([sys.executable, guard], check=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        verify(Path(folder))
