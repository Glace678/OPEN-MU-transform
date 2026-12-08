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

# The server's tokenizer counts are reproducible offline, not proof of a provider cache hit.
for threshold, expected in ((1024, (1886, 1877)), (4096, (7993, 6708)), (8192, (15691, 13028))):
    prefix = Path(argv[1] + f".shared{threshold}.txt").read_text(encoding="utf-8")
    counts = tuple(len(tiktoken.get_encoding(name).encode(prefix)) for name in ("cl100k_base", "o200k_base"))
    if counts != expected or min(counts) < threshold:
        raise SystemExit(f"shared {threshold}: authored corpus or tokenizer has changed: {counts}")
    print(f"shared {threshold}: {len(prefix.encode('utf-8'))} UTF-8 bytes; {counts}")
