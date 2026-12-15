#!/usr/bin/env python3
"""Keep generated game textures and script payloads out of the sources and the Windows package."""
from pathlib import Path
import hashlib
import sys

ROOT = Path(__file__).resolve().parents[1]


def check_sources():
    build = (ROOT / "launcher/CMakeLists.txt").read_text() + (ROOT / "CMakeLists.txt").read_text()
    for path in ("controller_prompts_data.c", "controller_prompts_glyphs_data.c", "controller_prompts.cpp"):
        if (ROOT / "launcher" / path).exists() or path in build:
            raise SystemExit(f"Legacy prompt source or build input found: {path}")
    for path in ("src/tearaway_pad_prompts.c", "src/tearaway_key_glyphs.c"):
        if path not in build:
            raise SystemExit(f"Missing native prompt implementation: {path}")


def check_binary(path):
    # Fingerprints of retired compressed blocks. Never store their contents here.
    fingerprints = {
        4335: "2ae076601a29918e9521ef987244b0bac1b0b89d5d8dba4af04dc737a0bfe809",
        2656: "923d473b52890336b425b768c098ae31eda10e036dfab57268febdac19271ee9",
        3827: "54dfd5f33ba2605d8ae87a0f15e45ae4a25b2ca35e2e5ed6ce27a793f0e46f2b",
        61137: "fdd019eed89a8b0e8cf5938b3dde4156c9ab3e269ca9321f495bb18b3f2a7384",
        1078: "2d82c3f1ad2ca594194c9dc43d4b21616ec0c0ceda6bfc21d89aad84ee745e8f",
        14695: "067266da8186f8f06d9ded67072b3ada33dc17df7a9aa1d3f159b045a2275498",
        15211: "d51e83fdbb806a35870c4106d031412379091cc4f910c37fa55c6cd966cfcd2f",
        17239: "9a0f84fa4975a16db7d406081a30db814cc3673d749b9b529954f787ffbd2838",
    }
    data = path.read_bytes()
    start = data.find(b"\x78\xda")
    while start >= 0:
        for size, digest in fingerprints.items():
            if hashlib.sha256(data[start:start+size]).hexdigest() == digest:
                raise SystemExit(f"Legacy prompt data in {path.name} at offset {start}")
        start = data.find(b"\x78\xda", start+2)


if __name__ == "__main__":
    check_sources()
    for arg in sys.argv[1:]:
        check_binary(Path(arg))
    print("Tearaway prompt checks passed")
