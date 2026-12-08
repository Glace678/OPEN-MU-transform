#!/usr/bin/env python3
"""Verify production prefixes in two public OpenAI tokenizers without API calls."""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import tiktoken


def measure_tokens(raw_bytes: bytes) -> dict[str, int]:
    text = raw_bytes.decode("utf-8")
    return {
        name: len(tiktoken.get_encoding(name).encode(text))
        for name in ("cl100k_base", "o200k_base")
    }


def verify_profile(base: str, profile: str, floor: int) -> bytes:
    path = Path(f"{base}.{profile}.txt")
    data = path.read_bytes()
    counts = measure_tokens(data)
    low = min(counts.values())
    high = max(counts.values())
    if low < floor:
        raise SystemExit(f"{profile} below token floor {floor}: {counts}")
    if profile == "compact" and high >= 1024:
        raise SystemExit(f"compact exceeded 1024 tokens: {counts}")
    if profile == "auto" and (low < 1150 or high > 1600):
        raise SystemExit(f"auto has wrong cache profile: {counts}")
    if profile == "auto" and not (4200 <= len(data) <= 5600):
        raise SystemExit(f"default production prefix out of byte range: {len(data)}")
    digest = hashlib.sha256(data).hexdigest().upper()[:16]
    print(f"{profile}: {len(data)} UTF-8 bytes; sha256={digest}...; {counts}")
    return data


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix_base", help="Base file path exported by NarrativeContract")
    parser.add_argument(
        "--min-static-tokens",
        type=int,
        default=4096,
        help="Minimum token floor required for the static cache profile",
    )
    args = parser.parse_args()
    profiles = (
        ("auto", 1024),
        ("compact", 0),
        ("extended", 4096),
        ("static", args.min_static_tokens),
    )
    rendered: dict[str, bytes] = {}
    for profile, floor in profiles:
        candidate = Path(f"{args.prefix_base}.{profile}.txt")
        if profile == "static" and not candidate.is_file():
            continue
        rendered[profile] = verify_profile(args.prefix_base, profile, floor)

    rewritten = Path(f"{args.prefix_base}.static-rewritten.txt")
    if "static" in rendered and rewritten.is_file():
        after = rewritten.read_bytes()
        if rendered["static"] != after:
            raise SystemExit("static prefix drifted after worldline rewrite")
        digest = hashlib.sha256(after).hexdigest().upper()
        print(f"static invariance verified across worldline rewrite: sha256={digest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
