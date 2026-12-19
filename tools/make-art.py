#!/usr/bin/env python3
"""Generate the original Países Muse Charm 3DS HOME icon, banner and silent loop."""

import os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OUT = os.path.join(ROOT, "resources")
os.makedirs(OUT, exist_ok=True)

def font(name, size, bold=False):
    """First Windows/DejaVu font that exists, else Pillow's default."""
    candidates = [
        r"C:\Windows\Fonts\%s%s.ttf" % (name, "b" if bold else ""),
        "/usr/share/fonts/truetype/dejavu/%s%s.ttf" % (name, "b" if bold else ""),
    ]
    for path in candidates:
        if os.path.exists(path):
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))


def vgrad(size, top, bot):
    w, h = size
    img = Image.new("RGBA", size)
    d = ImageDraw.Draw(img)
    for y in range(h):
        t = y / max(1, h - 1)
        d.line([(0, y), (w, y)], fill=lerp(top, bot, t) + (255,))
    return img


def make_icon():
    size = 384
    img = vgrad((size, size), (13, 59, 52), (9, 36, 42))
    draw = ImageDraw.Draw(img)
    draw.rounded_rectangle((52, 52, 332, 332), radius=93, fill="#caefd8")
    draw.rounded_rectangle((158, 103, 226, 229), radius=34, fill="#144e48")
    draw.arc((124, 147, 260, 271), 0, 180, fill="#144e48", width=15)
    draw.line((192, 264, 192, 293), fill="#144e48", width=15)
    draw.line((161, 293, 223, 293), fill="#144e48", width=15)
    img.convert("RGB").resize((48, 48), Image.Resampling.LANCZOS).save(os.path.join(OUT, "icon.png"))


def make_banner():
    img = vgrad((256, 128), (13, 59, 52), (9, 36, 42))
    icon = Image.open(os.path.join(OUT, "icon.png")).resize((62, 62), Image.Resampling.LANCZOS)
    img.paste(icon, (180, 27))
    draw = ImageDraw.Draw(img)
    draw.text((16, 22), "Países Muse", font=font("DejaVuSans", 22, bold=True), fill="#f6fffa")
    draw.text((16, 56), "Charm 3DS", font=font("DejaVuSans", 20), fill="#caefd8")
    draw.rounded_rectangle((16, 96, 58, 99), radius=1, fill="#91e1b0")
    img.convert("RGB").save(os.path.join(OUT, "banner.png"))


def make_banner_tune():
    """
    bannertool's makebanner refuses to run without -a, so the banner needs an
    audio track even though the app has no jingle. 3 seconds of stereo
    silence at 22050 Hz matches what the home menu expects to loop.
    """
    import wave

    path = os.path.join(OUT, "banner.wav")
    frames = 22050 * 3
    with wave.open(path, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(22050)
        w.writeframes(b"\x00\x00" * frames)
    print("wrote resources/banner.wav  silent, 3.0s")


if __name__ == "__main__":
    make_icon()
    make_banner()
    make_banner_tune()
