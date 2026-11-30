#!/usr/bin/env python3
"""Generate macOS AppIcon.icns and Windows AppIcon.ico for LunarEditor."""

from pathlib import Path
import shutil
import subprocess
import sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont


def load_font(size: int) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    candidates = [
        "/System/Library/Fonts/SFNS.ttf",
        "/System/Library/Fonts/SFCompact.ttf",
        "/System/Library/Fonts/HelveticaNeue.ttc",
        "/Library/Fonts/Arial Bold.ttf",
    ]
    for path in candidates:
        p = Path(path)
        if p.exists():
            try:
                return ImageFont.truetype(str(p), size=size)
            except OSError:
                continue
    return ImageFont.load_default()


def render_master_icon(size: int = 1024) -> Image.Image:
    # Oversample 2x for razor-sharp anti-aliasing
    s = size * 2
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))

    # macOS Big Sur / Sonoma / Sequoia icon safe inset (~10% padding around rounded squircle)
    margin = int(s * 0.095)
    box = (margin, margin, s - margin, s - margin)
    radius = int((s - 2 * margin) * 0.225)

    # Rounded square alpha mask
    mask = Image.new("L", (s, s), 0)
    ImageDraw.Draw(mask).rounded_rectangle(box, radius=radius, fill=255)

    # Deep midnight navy vertical gradient background
    bg = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    px = bg.load()
    y0, y1 = box[1], box[3]
    span = max(1, y1 - y0)
    for y in range(y0, y1):
        t = (y - y0) / span
        r = int(28 * (1 - t) + 12 * t)
        g = int(46 * (1 - t) + 21 * t)
        b = int(74 * (1 - t) + 38 * t)
        for x in range(box[0], box[2]):
            px[x, y] = (r, g, b, 255)

    # Subtle lunar eclipse glow halo behind the mark (top-right offset)
    glow = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    cx, cy = int(s * 0.64), int(s * 0.34)
    rad = int(s * 0.25)
    gd.ellipse((cx - rad, cy - rad, cx + rad, cy + rad), fill=(98, 158, 242, 75))
    glow = glow.filter(ImageFilter.GaussianBlur(radius=int(s * 0.09)))
    bg = Image.alpha_composite(bg, glow)

    # Subtle crisp lunar crescent ring accent in upper-right
    ring = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    rd = ImageDraw.Draw(ring)
    r_outer = int(s * 0.16)
    rcx, rcy = int(s * 0.72), int(s * 0.28)
    rd.ellipse((rcx - r_outer, rcy - r_outer, rcx + r_outer, rcy + r_outer),
               outline=(124, 178, 255, 85), width=max(4, int(s * 0.008)))
    bg = Image.alpha_composite(bg, ring)

    # Composite masked background onto canvas
    img.paste(bg, (0, 0), mask)

    # Crisp inner border stroke matching LunarEditor's AE brand badge (#2f4c73 -> #4b79b8)
    border = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    bd = ImageDraw.Draw(border)
    bw = max(6, int(s * 0.014))
    inset = margin + bw // 2
    bd.rounded_rectangle((inset, inset, s - inset, s - inset),
                         radius=max(10, radius - bw // 2),
                         outline=(78, 126, 196, 175), width=bw)
    img = Image.alpha_composite(img, border)

    # Bold centered "Lr" monogram (pure vector-drawn geometric L + crisp r, or clean font)
    # Using bold geometric vector strokes guarantees identical rendering across all platforms!
    mark = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    md = ImageDraw.Draw(mark)
    color = (146, 198, 255, 255)
    stroke_w = int(s * 0.068)

    # "L" geometry (left side)
    lx = int(s * 0.27)
    ly_top = int(s * 0.30)
    ly_bot = int(s * 0.70)
    lw = int(s * 0.22)
    md.rounded_rectangle((lx, ly_top, lx + stroke_w, ly_bot), radius=stroke_w // 4, fill=color)
    md.rounded_rectangle((lx, ly_bot - stroke_w, lx + lw, ly_bot), radius=stroke_w // 4, fill=color)

    # "r" geometry (right side)
    rx = int(s * 0.555)
    ry_top = int(s * 0.415)
    ry_bot = ly_bot
    md.rounded_rectangle((rx, ry_top, rx + stroke_w, ry_bot), radius=stroke_w // 4, fill=color)
    # Curved shoulder of lowercase "r"
    arc_box = (rx, ry_top, rx + int(s * 0.23), ry_top + int(s * 0.23))
    md.arc(arc_box, start=180, end=300, fill=color, width=stroke_w)
    # Rounded cap on top-right end of "r" arm
    cap_x = rx + int(s * 0.168)
    cap_y = ry_top + int(s * 0.044)
    cap_r = stroke_w // 2
    md.ellipse((cap_x - cap_r, cap_y - cap_r, cap_x + cap_r, cap_y + cap_r), fill=color)

    # Subtle blue drop shadow under monogram
    shadow = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    shadow.paste((8, 16, 30, 140), (0, int(s * 0.015)), mark.split()[3])
    shadow = shadow.filter(ImageFilter.GaussianBlur(radius=int(s * 0.018)))
    img = Image.alpha_composite(img, shadow)
    img = Image.alpha_composite(img, mark)

    return img.resize((size, size), Image.Resampling.LANCZOS)


def main() -> int:
    root = Path(__file__).resolve().parent
    macos_dir = root / "macos"
    win_dir = root / "windows"
    macos_dir.mkdir(parents=True, exist_ok=True)
    win_dir.mkdir(parents=True, exist_ok=True)

    master = render_master_icon(1024)
    master_png = root / "icon_1024.png"
    master.save(master_png, format="PNG")
    print(f"Wrote {master_png}")

    # Windows multi-resolution .ico
    ico_path = win_dir / "AppIcon.ico"
    master.save(
        ico_path,
        format="ICO",
        sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)],
    )
    print(f"Wrote {ico_path}")

    # macOS .icns via iconutil (macOS only)
    if sys.platform == "darwin" and shutil.which("iconutil"):
        iconset = macos_dir / "AppIcon.iconset"
        if iconset.exists():
            shutil.rmtree(iconset)
        iconset.mkdir()
        specs = [
            (16, "icon_16x16.png"),
            (32, "icon_16x16@2x.png"),
            (32, "icon_32x32.png"),
            (64, "icon_32x32@2x.png"),
            (128, "icon_128x128.png"),
            (256, "icon_128x128@2x.png"),
            (256, "icon_256x256.png"),
            (512, "icon_256x256@2x.png"),
            (512, "icon_512x512.png"),
            (1024, "icon_512x512@2x.png"),
        ]
        for px, name in specs:
            master.resize((px, px), Image.Resampling.LANCZOS).save(iconset / name, format="PNG")
        icns_path = macos_dir / "AppIcon.icns"
        subprocess.run(["iconutil", "-c", "icns", str(iconset), "-o", str(icns_path)], check=True)
        shutil.rmtree(iconset)
        print(f"Wrote {icns_path}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
