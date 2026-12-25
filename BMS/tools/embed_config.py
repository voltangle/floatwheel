#!/usr/bin/env python3
"""Wrap VESC Tool config XML in its qCompress-compatible binary format."""

import struct
import sys
import zlib
from pathlib import Path


def main() -> None:
    if len(sys.argv) != 3:
        raise SystemExit("usage: embed_config.py INPUT.xml OUTPUT.bin")

    source = Path(sys.argv[1])
    destination = Path(sys.argv[2])
    xml = source.read_bytes()
    payload = struct.pack(">I", len(xml)) + zlib.compress(xml, level=9)

    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(payload)


if __name__ == "__main__":
    main()
