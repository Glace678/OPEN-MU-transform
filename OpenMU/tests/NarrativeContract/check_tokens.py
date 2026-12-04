#!/usr/bin/env python3
"""Verify the real production prefix in two public OpenAI tokenizers, without API calls."""
from pathlib import Path
from sys import argv
import tiktoken

for profile, floor in (("auto", 1024), ("compact", 0), ("extended", 4096)):
    data = Path(argv[1] + "." + profile + ".txt").read_bytes()
    counts = {name: len(tiktoken.get_encoding(name).encode(data.decode("utf-8"))) for name in ("cl100k_base", "o200k_base")}
    if min(counts.values()) < floor or (profile == "compact" and max(counts.values()) >= 1024) or (profile == "auto" and (min(counts.values()) < 1150 or max(counts.values()) > 1600)):
        raise SystemExit(f"{profile} has wrong cache profile: {counts}")
    if profile == "auto" and not (4200 <= len(data) <= 5600):
        raise SystemExit(f"default production prefix out of byte range: {len(data)}")
    print(f"{profile}: {len(data)} UTF-8 bytes; {counts}")
