#!/usr/bin/env python3
"""Core must not include a higher layer. Only two frozen aggregate shims
may retain the reviewed legacy edges. Removing an edge requires shrinking
the baseline; adding runtime code to the baseline is never permitted."""
import posixpath
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SRC = ROOT / "src" / "source"
HIGHER = {"App", "UI", "Render", "Network", "World", "GameLogic", "Data",
          "Scenes", "Camera", "Audio", "Character", "GameShop", "Engine", "MuEditor"}
INCLUDE_RE = re.compile(r'\s*#\s*include\s*["<]([^">]+)[">]')
SHIMS = {"src/source/Core/Globals/_define.h", "src/source/Core/Globals/_struct.h"}
MAX_SHIM_EDGES = 47

# The guard compares dependency *edges* ("file:included-header") only. Line
# numbers are intentionally excluded so that reformatting (which shifts lines)
# never reports a spurious violation. Baseline entries may still carry a legacy
# ":<line>:" segment; it is stripped on load.
EDGE_RE = re.compile(r'^(.*?):(?:\d+:)?(.+)$')


def edge(entry):
    m = EDGE_RE.match(entry)
    return f"{m.group(1)}:{m.group(2)}" if m else entry


def upper_aliases():
    """Resolve old basename-only includes that name higher headers; same-directory imports stay local."""
    aliases = {}
    for layer in sorted(HIGHER):
        for source in (SRC / layer).rglob("*"):
            if source.suffix.lower() in {".h", ".hpp", ".hxx", ".inl", ".inc"}:
                aliases.setdefault(source.name, source.relative_to(SRC).as_posix())
    return aliases


def include_path(path, name, aliases):
    """Map equivalent stencil spellings onto one directed edge. The historical shared PCH is not a layer API."""
    parts = Path(name).parts
    if "MuEditor" in parts:
        return "/".join(parts[parts.index("MuEditor"):])
    if name.startswith("."):
        resolved = (path.parent / name).resolve()
        if resolved.is_relative_to(SRC):
            return resolved.relative_to(SRC).as_posix()
    name = posixpath.normpath(name)
    if "/" not in name and name != "stdafx.h" and not (path.parent / name).is_file():
        return aliases.get(name, name)
    return name


def scan():
    """Return (edges, line_of) where edges is the dependency-edge set and
    line_of maps each edge to its current line number for reporting."""
    aliases = upper_aliases()
    found = set()
    line_of = {}
    for p in (SRC / "Core").rglob("*"):
        if p.suffix.lower() not in (".h", ".cpp", ".hpp", ".inc", ".inl", ".cc", ".cxx", ".hxx", ".c", ".m", ".mm"):
            continue
        rel = p.relative_to(ROOT).as_posix()
        for i, line in enumerate(p.read_text(encoding="utf-8",
                                             errors="replace").splitlines(), 1):
            m = INCLUDE_RE.match(line)
            if not m:
                continue
            inc = include_path(p, m.group(1).replace("\\", "/"), aliases)
            if inc.split("/")[0] in HIGHER:
                e = f"{rel}:{inc}"
                found.add(e)
                line_of[e] = i
    return found, line_of


def main():
    baseline_file = HERE / "core_includes_baseline.txt"
    baseline = {edge(l) for l in baseline_file.read_text(
        encoding="utf-8").splitlines() if l.strip()}
    found, line_of = scan()
    new = sorted(found - baseline)
    removed = sorted(baseline - found)
    print(f"Core->higher includes: current={len(found)} "
          f"baseline={len(baseline)} new={len(new)} resolved={len(removed)}")
    for n in new:
        print("NEW VIOLATION:", f"{n} (line {line_of.get(n, '?')})")
    for r in removed:
        print("RESOLVED (shrink baseline):", r)
    runtime = sorted(e for e in baseline if e.split(":", 1)[0] not in SHIMS)
    if runtime or len(baseline) > MAX_SHIM_EDGES:
        print("FAIL: only the two reviewed compatibility shims may be in the baseline (at most 47 edges).")
        return 1
    if new or removed:
        print("FAIL: remove the reverse dependency or shrink the stale baseline.")
        return 1
    print("PASS: Core runtime has no reverse includes.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
