#!/usr/bin/env python3
"""Generate a synthetic AEP fixture using standard big-endian RIFX LIST framing."""

from pathlib import Path
import struct


def chunk(tag: bytes, payload: bytes) -> bytes:
    data = tag + struct.pack(">I", len(payload)) + payload
    if len(payload) & 1:
        data += b"\0"
    return data


def list_chunk(list_type: bytes, children: bytes) -> bytes:
    return chunk(b"LIST", list_type + children)


def main() -> None:
    property_node = chunk(b"tdmn", b"property")
    group = list_chunk(b"parT", property_node)
    layer = b"".join(
        [
            list_chunk(b"tdgp", group),
            chunk(b"pard", bytes([0, 1, 2, 3, 4])),
            chunk(b"ldat", b"layer-data"),
            chunk(b"lhd3", b"header"),
        ]
    )
    comp = list_chunk(b"Layr", layer)
    item = list_chunk(b"Comp", comp)
    folder = list_chunk(b"Item", item)
    effects = b"".join(
        [
            chunk(b"pjef", b"ADBE Fill"),
            chunk(b"pjef", b"PEDG"),
            chunk(b"pjef", b"ADBE Tile"),
            chunk(b"pjef", b"Unknown Synthetic Effect"),
        ]
    )
    form = b"Egg!" + b"".join(
        [
            chunk(b"head", b"synthetic-version"),
            list_chunk(b"eflp", effects),
            list_chunk(b"Fold", folder),
        ]
    )
    data = b"RIFX" + struct.pack(">I", len(form)) + form
    output = Path(__file__).with_name("synthetic.aep")
    output.write_bytes(data)


if __name__ == "__main__":
    main()
