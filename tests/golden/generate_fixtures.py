#!/usr/bin/env python3
"""Generate the analytic core and active compute shader golden fixtures.

The fixtures are analytic, not blessed GPU output:
- ocio_gray_32.rgba: ACEScg 0.18 grey through the fixed ACEScg->sRGB transform.
- solid_linear_8.rgba: linear (0.25, 0.5, 0.75) background.
"""
from __future__ import annotations

import math
import pathlib
import struct

ROOT = pathlib.Path(__file__).resolve().parent / "fixtures"


def write_frame(name: str, width: int, height: int, flags: int, pixel: list[int]) -> None:
    write_pixels(name, width, height, flags, pixel * (width * height))


def write_pixels(name, width, height, flags, pixels):
    header = b"LUNARGF1" + struct.pack("<IIII", width, height, 0, flags)
    (ROOT / name).write_bytes(header + bytes(pixels))


# These references evaluate the documented compute approximations on a scalar
# CPU raster. Coordinates are pixel centers; nearest sampling floors the
# pixel-space position. Quantize storage passes to binary16.
SIZE = 16
COORDS = [(x, y) for y in range(SIZE) for x in range(SIZE)]
LUMA = (0.2126, 0.7152, 0.0722)


def half(pixel):
    return struct.unpack("<4e", struct.pack("<4e", *pixel))


def raster(fn):
    return [half(fn(x, y)) for x, y in COORDS]


def pattern(x, y):
    if 2 <= x < 7 and 3 <= y < 10:
        return (0.75, 0.375, 0.125, 1.0)
    if 9 <= x < 14 and 5 <= y < 13:
        return (0.125, 0.4375, 0.25, 0.5)
    if 5 <= x < 8 and 11 <= y < 14:
        return (0.9375, 0.09375, 0.5625, 0.75)
    return (0.0, 0.0, 0.0, 0.0)


def sample(image, x, y):
    col, row = (min(SIZE - 1, max(0, math.floor(v))) for v in (x, y))
    return image[row * SIZE + col]


def mean(pixels):
    return tuple(sum(values) / len(pixels) for values in zip(*pixels))


def box_blur(image):
    horizontal = raster(lambda x, y: mean([
        sample(image, x + k, y) for k in range(-4, 5)
    ]))
    return raster(lambda x, y: mean([
        sample(horizontal, x, y + k) for k in range(-4, 5)
    ]))


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def unit(vector):
    length = math.hypot(*vector)
    return tuple(v / length for v in vector)


def add_rgb(pixel, rgb):
    return (*(a + b for a, b in zip(pixel, rgb)), pixel[3])


def mix(a, b, t):
    return (1 - t) * a + t * b


def noise_hash(x, y):
    mask = 0xffffffff
    x, y = (int(math.fmod(v, 65536)) for v in (x, y))
    bits = ((x * 0x9e3779b9) ^ (y * 0x85ebca6b)) & mask
    bits = ((bits ^ (bits >> 16)) * 0x7feb352d) & mask
    bits = ((bits ^ (bits >> 15)) * 0x846ca68b) & mask
    return ((bits ^ (bits >> 16)) >> 8) / 2**24


def noise(x, y):
    ix, iy = math.floor(x), math.floor(y)
    tx, ty = x - ix, y - iy
    sx, sy = (t * t * (3 - 2 * t) for t in (tx, ty))
    rows = [mix(noise_hash(ix, row), noise_hash(ix + 1, row), sx)
            for row in (iy, iy + 1)]
    return mix(*rows, sy)


def fbm(x, y):
    return (2 * noise(x, y) + noise(2 * x, 2 * y)) / 3


def compute_references():
    source = raster(pattern)
    bright = raster(lambda x, y: (
        *(max(c - 0.25 * pattern(x, y)[3], 0) for c in pattern(x, y)[:3]),
        pattern(x, y)[3],
    ))
    glow = box_blur(bright)
    yield "deep-glow", [
        half(add_rgb(p, (q[0], q[1] / 2, q[2] / 4))) for p, q in zip(source, glow)
    ]

    yield "blur-mocurves", raster(lambda x, y: mean([
        pattern((x + dx) % SIZE, y) for dx in (-6, 0, 6)
    ]))

    def edge_rays(x, y):
        cx, cy = x + 0.5, y + 0.5
        dx, dy = unit((cx - 3 + 16e-6, cy - 11 + 16e-6))

        def contribution(distance):
            sx, sy = cx + dx * distance, cy + dy * distance
            weights = (1, 2, 1)
            gx = sum(w * (dot(sample(source, sx + 1, sy + k), LUMA)
                          - dot(sample(source, sx - 1, sy + k), LUMA))
                     for k, w in zip((-1, 0, 1), weights))
            gy = sum(w * (dot(sample(source, sx + k, sy + 1), LUMA)
                          - dot(sample(source, sx + k, sy - 1), LUMA))
                     for k, w in zip((-1, 0, 1), weights))
            edge = min(math.hypot(gx, gy), 1)
            return tuple(c * edge for c in sample(source, sx, sy)[:3])

        rays = mean([contribution(k * 4 / 3) for k in range(3)])
        return add_rgb(pattern(x, y), (r * t * 0.75 for r, t in zip(rays, (0.5, 1, 0.25))))

    yield "edge-rays", raster(edge_rays)

    def sharpen(p, q):
        delta = tuple(a - b for a, b in zip(p[:3], q[:3]))
        return half(add_rgb(p, (0.75 * d for d in delta))) if math.hypot(*delta) >= 0.125 else p

    yield "unsharp-mask", [sharpen(p, q) for p, q in zip(source, box_blur(source))]

    def displace(x, y):
        u, v = (x + 0.5) / 8, (y + 0.5) / 8
        dx = 7 * (fbm(u, v) - 0.5)
        dy = 7 * (fbm(u + 37.17, v + 91.31) - 0.5)
        return sample(source, x + 0.5 + dx, y + 0.5 + dy)

    yield "turbulent-displace", raster(displace)

    def ripple(x, y):
        cx, cy = x + 0.5, y + 0.5
        delta = (cx - 6, cy - 8)
        dx, dy = unit(delta)
        wave = 3.25 * math.sin(math.hypot(*delta) * 9 / SIZE + 0.25)
        return tuple(0.625 * c for c in sample(source, cx + dx * wave, cy + dy * wave))

    yield "ripple-dissolve", raster(ripple)

    def shadow(x, y):
        alpha = sample(source, x - 4, y)[3] * 0.75
        return (alpha / 4, alpha / 2, alpha * 0.75, alpha)

    yield "drop-shadow", [
        half(tuple(a + (1 - p[3]) * b for a, b in zip(p, q)))
        for p, q in zip(source, box_blur(raster(shadow)))
    ]

    def bevel(x, y):
        gx = sample(source, x - 1, y)[3] - sample(source, x + 1, y)[3]
        gy = sample(source, x, y - 1)[3] - sample(source, x, y + 1)[3]
        normal = unit((3 * gx, 3 * gy, 1))
        light = (0.8, 0, 0.6)
        halfway = unit((light[0], light[1], light[2] + 1))
        diffuse = max(0, dot(normal, light))
        specular = max(0, dot(normal, halfway)) ** 24
        p = pattern(x, y)
        intensity = (0.6 * diffuse + 0.4 * specular) * 0.75 * p[3]
        return add_rgb(p, (intensity / 4, intensity / 2, intensity))

    yield "bevel-alpha", raster(bevel)

    def led(x, y):
        px, py = x // 5 * 5 + 2, y // 5 * 5 + 2
        mask = math.hypot(x - px, y - py) <= 2.5
        pixel = sample(source, px, py)
        p = pattern(x, y)
        rgb = (mix(a, b * t * 1.5 * mask, 0.75)
               for a, b, t in zip(p, pixel, (0.5, 1.0, 0.75)))
        return (*rgb, p[3])

    yield "led", raster(led)

    def jpeg(x, y):
        bx, by = x // 5, y // 5
        pixel = sample(source, bx * 5 + 2, by * 5 + 2)
        keep = noise_hash(bx, by) > 0.2
        p = pattern(x, y)
        rgb = (mix(a, math.floor(b * 11 + 0.5) / 11 * keep, 0.75)
               for a, b in zip(p[:3], pixel[:3]))
        return (*rgb, p[3])

    yield "jpeg", raster(jpeg)

    def folded(x, y):
        u, v = (x + 0.5) * 3 / SIZE, (y + 0.5) * 3 / SIZE
        nx = 0.8 * (fbm(u, v) - 0.5)
        ny = 0.8 * (fbm(u + 41.3, v + 17.7) - 0.5)
        angle = math.radians(35)
        light = unit((math.cos(angle), math.sin(angle), 0.8))
        p = pattern(x, y)
        shade = max(0, dot(unit((nx, ny, 1)), light)) * 0.8 * p[3]
        return add_rgb(p, (shade / 2, shade / 4, shade * 0.75))

    yield "folded", raster(folded)


def main() -> None:
    ROOT.mkdir(parents=True, exist_ok=True)
    write_frame("ocio_gray_32.rgba", 32, 32, 2, [118, 118, 118, 255])
    write_frame("solid_linear_8.rgba", 8, 8, 0, [64, 128, 191, 255])
    write_frame("blend_multiply_4.rgba", 4, 4, 0, [38, 38, 38, 255])
    write_frame("matte_alpha_4.rgba", 4, 4, 0, [140, 153, 166, 255])
    write_frame("fused_invert_4.rgba", 4, 4, 0, [191, 191, 191, 255])
    write_frame("compute_identity_4.rgba", 4, 4, 0, [64, 64, 64, 255])
    for name, pixels in compute_references():
        rgba8 = (math.floor(min(1, max(0, v)) * 255 + 0.5) for p in pixels for v in p)
        write_pixels(f"active_{name}_16.rgba", SIZE, SIZE, 0, rgba8)


if __name__ == "__main__":
    main()
