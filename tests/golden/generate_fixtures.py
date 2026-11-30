#!/usr/bin/env python3
"""Generate the tiny M3.3 shader golden fixtures.

The fixtures are analytic, not blessed GPU output:
- ocio_gray_32.rgba: ACEScg 0.18 grey through the fixed ACEScg->sRGB transform.
- solid_linear_8.rgba: linear (0.25, 0.5, 0.75) background.
"""
from __future__ import annotations

import pathlib
import struct

ROOT = pathlib.Path(__file__).resolve().parent / "fixtures"


def write_frame(name: str, width: int, height: int, flags: int, pixel: list[int]) -> None:
    pixels = pixel * (width * height)
    header = b"LUNARGF1" + struct.pack("<IIII", width, height, 0, flags)
    (ROOT / name).write_bytes(header + bytes(pixels))


def main() -> None:
    ROOT.mkdir(parents=True, exist_ok=True)
    write_frame("ocio_gray_32.rgba", 32, 32, 2, [118, 118, 118, 255])
    write_frame("solid_linear_8.rgba", 8, 8, 0, [64, 128, 191, 255])
    write_frame("blend_multiply_4.rgba", 4, 4, 0, [38, 38, 38, 255])
    write_frame("matte_alpha_4.rgba", 4, 4, 0, [140, 153, 166, 255])
    write_frame("fused_invert_4.rgba", 4, 4, 0, [191, 191, 191, 255])
    write_frame("compute_identity_4.rgba", 4, 4, 0, [64, 64, 64, 255])


if __name__ == "__main__":
    main()
