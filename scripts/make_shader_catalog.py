#!/usr/bin/env python3
"""Build a Tearaway startup recipe catalog from one game build's cache and recordings."""

import argparse
from pathlib import Path
import struct
import zlib


CAPTURE_VERSION = 3
CATALOG_VERSION = 4
CODE_SEARCH = struct.Struct("<IIQ16s")
CODE_LOCATION = struct.Struct("<IIIIQ")


def seal_pipeline(body):
    checksum = 0xCBF29CE484222325
    for octet in body:
        checksum = ((checksum ^ octet) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return bytes(body) + struct.pack("<4sIQ", b"ALNB", len(body), checksum)


def pipeline_entry(blob):
    """Keep inactive storage out of the distributed Windows x64 pipeline catalog."""
    if len(blob) < 24 or seal_pipeline(blob[:-16]) != blob:
        raise ValueError("invalid pipeline checksum")
    version, compute = struct.unpack_from("<II", blob)
    if version != 11 or compute not in (0, 1):
        raise ValueError("unsupported pipeline layout")
    if compute:
        return blob

    # GraphicsPipeline::SerializationSupport writes three full static_vectors,
    # even with dynamic vertex input. Only the active elements and size are used.
    body = bytearray(blob[:-16])
    if len(body) < 1600:
        raise ValueError("truncated graphics pipeline")
    offset = 8 + 352  # header and GraphicsPipelineKey
    for stride in (16, 12, 8):
        end = offset + 32 * stride
        count, = struct.unpack_from("<Q", body, end)
        if count > 32:
            raise ValueError("invalid vertex input count")
        body[offset + count * stride:end] = bytes((32 - count) * stride)
        offset = end + 8
    if struct.unpack_from("<I", body, offset)[0] != 24:
        raise ValueError("unexpected multisample state layout")
    body[offset + 4:offset + 8] = bytes(4)  # alignment before pNext
    return seal_pipeline(body)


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
    pipelines = [pipeline_entry(path.read_bytes()) for path in sorted(cache.glob("*.key"))]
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
