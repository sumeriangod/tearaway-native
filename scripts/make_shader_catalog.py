#!/usr/bin/env python3
"""Build the Tearaway 1.04 startup recipe catalog from one cache and its recordings."""

import argparse
from pathlib import Path
import struct
import zlib


CAPTURE_VERSION = 3
CATALOG_VERSION = 4
CODE_SEARCH = struct.Struct("<IIQ16s")
CODE_LOCATION = struct.Struct("<IIIIQ")


def locate_code(search, sources):
    size, crc, digest, prefix = search
    if not size:
        return CODE_LOCATION.pack(0, 0, 0, 0, 0)

    signature = prefix[:size]
    for index, (_, data) in enumerate(sources):
        offset = data.find(signature)
        while offset != -1:
            end = offset + size
            if end <= len(data) and zlib.crc32(data[offset:end]) == crc:
                return CODE_LOCATION.pack(index, offset, size, crc, digest)
            offset = data.find(signature, offset + 1)

    raise ValueError(f"{size}-byte shader {digest:016x} was not found in the installed game")


def shader_entry(path, sources, slots):
    data = path.read_bytes()
    body = 4 + 2 * CODE_SEARCH.size
    if len(data) <= body or struct.unpack_from("<I", data)[0] != CAPTURE_VERSION:
        raise ValueError(f"incompatible shader recording {path}")
    try:
        program = locate_code(CODE_SEARCH.unpack_from(data, 4), sources)
        geometry = locate_code(CODE_SEARCH.unpack_from(data, 4 + CODE_SEARCH.size), sources)
    except ValueError as error:
        raise ValueError(f"{path.name}: {error}") from error
    shader_hash, permutation = struct.unpack_from("<QI", data, body)
    mixed = (permutation + 0x9E3779B9 + (shader_hash << 12) + (shader_hash >> 4))
    slot_key = (shader_hash ^ mixed) & ((1 << 64) - 1)
    try:
        specialization = slots[f"{slot_key:#018x}.slot"].read_bytes()
    except KeyError as error:
        raise ValueError(f"{path.name}: missing the recorded pipeline specialization") from error
    return program + geometry + struct.pack("<I", len(specialization)) + specialization + data[body:]


def build_catalog(game, cache, recordings):
    paths = [game / "eboot.bin", *sorted((game / "shaders").glob("*.mojo"))]
    sources = [(path.relative_to(game).as_posix().encode("utf-8"), path.read_bytes())
               for path in paths]
    captured = {path.name: path for directory in recordings
                for path in directory.glob("*.capture")}
    slots = {path.name: path for directory in recordings for path in directory.glob("*.slot")}
    if not captured:
        raise ValueError("the recording directories contain no shaders")
    shaders = [shader_entry(path, sources, slots) for _, path in sorted(captured.items())]
    pipelines = [path.read_bytes() for path in sorted(cache.glob("*.key"))]
    if not pipelines:
        raise ValueError("the recorded cache contains no pipelines")

    data = bytearray(struct.pack("<4sIIII", b"TWSR", CATALOG_VERSION, len(sources),
                                 len(shaders), len(pipelines)))
    for name, _ in sources:
        data.extend(struct.pack("<Q", len(name)))
        data.extend(name)
    for entry in shaders + pipelines:
        data.extend(struct.pack("<I", len(entry)))
        data.extend(entry)
    print(f"{len(shaders)} shader variants, {len(pipelines)} pipelines, {len(sources)} game files")
    return struct.pack("<I", len(data)) + zlib.compress(data, level=9)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", type=Path, required=True)
    parser.add_argument("--cache", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("recordings", type=Path, nargs="+")
    args = parser.parse_args()
    try:
        catalog = build_catalog(args.game, args.cache, args.recordings)
    except (OSError, ValueError, struct.error) as error:
        parser.exit(1, f"{error}\n")
    args.output.write_bytes(catalog)
    print(f"Wrote {len(catalog)} bytes to {args.output}")


if __name__ == "__main__":
    main()
