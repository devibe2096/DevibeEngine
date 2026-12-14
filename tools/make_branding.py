"""Draws the placeholder editor icon and splash picture into branding/.

These are stand-ins. To use your own, just replace branding/icon.png (square, 256x256 is best)
and branding/splash.png (16:9, 1280x720 is best) - no code change needed. Run this script only
to get the placeholders back:  python tools/make_branding.py
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = Path(__file__).resolve().parent.parent / "branding"
NAVY = (22, 27, 44)
NAVY2 = (38, 48, 78)
ORANGE = (245, 166, 60)
CREAM = (250, 240, 222)
SHADE = (196, 120, 40)


def cube(draw, cx, cy, s):
    """An isometric block (the engine's building piece), centre (cx, cy), half width s."""
    h = s * 0.58
    top = [(cx, cy - h * 2), (cx + s, cy - h), (cx, cy), (cx - s, cy - h)]
    left = [(cx - s, cy - h), (cx, cy), (cx, cy + h * 2), (cx - s, cy + h)]
    right = [(cx + s, cy - h), (cx, cy), (cx, cy + h * 2), (cx + s, cy + h)]
    draw.polygon(top, fill=ORANGE)
    draw.polygon(left, fill=CREAM)
    draw.polygon(right, fill=SHADE)


def gradient(w, h):
    img = Image.new("RGB", (w, h), NAVY)
    px = img.load()
    for y in range(h):
        t = y / max(1, h - 1)
        c = tuple(int(NAVY2[i] * (1 - t) + NAVY[i] * t) for i in range(3))
        for x in range(w):
            px[x, y] = c
    return img


def icon(size=256):
    scale = 4  # draw big, then shrink: smooth edges
    S = size * scale
    bg = gradient(S, S).convert("RGBA")
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, S - 1, S - 1], radius=S * 0.22, fill=255)
    out = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    out.paste(bg, (0, 0), mask)
    cube(ImageDraw.Draw(out), S * 0.5, S * 0.5, S * 0.32)
    return out.resize((size, size), Image.LANCZOS)


def font(names, size):
    for n in names:
        try:
            return ImageFont.truetype(n, size)
        except OSError:
            pass
    return ImageFont.load_default()


def splash(w=1280, h=720):
    img = gradient(w, h).convert("RGBA")
    glow = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    ImageDraw.Draw(glow).ellipse([w * 0.12, h * 0.1, w * 0.48, h * 0.85], fill=(245, 166, 60, 60))
    img = Image.alpha_composite(img, glow.filter(ImageFilter.GaussianBlur(80)))
    d = ImageDraw.Draw(img)
    cube(d, w * 0.3, h * 0.5, h * 0.22)
    title = font(["segoeuib.ttf", "arialbd.ttf"], 92)
    sub = font(["segoeui.ttf", "arial.ttf"], 30)
    d.text((w * 0.47, h * 0.36), "Devibe", font=title, fill=(255, 255, 255))
    d.text((w * 0.47, h * 0.36 + 100), "Engine", font=title, fill=ORANGE)
    d.text((w * 0.475, h * 0.36 + 220), "editor", font=sub, fill=(170, 180, 205))
    return img


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    icon().save(OUT / "icon.png")
    splash().save(OUT / "splash.png")
    print("wrote", OUT / "icon.png", "and", OUT / "splash.png")
