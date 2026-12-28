#!/usr/bin/env python3
"""Make the Captain Claw pictures for the PS Vita, and put them in a .vpk.

The pictures are made from claw_art.zip, which is the original game's artwork.
It is not part of this repository, and neither are the pictures made from it
(platform/vita/branding/ is in .gitignore).

  scripts/vita_branding.py pictures claw_art.zip
      writes icon0.png, bg.png and startup.png to platform/vita/branding/
  scripts/vita_branding.py vpk in.vpk out.vpk
      copies in.vpk with those pictures and the name "Captain Claw"

Needs Python 3.9+ and, for "pictures", Pillow.
"""
import argparse
import io
import os
import pathlib
import struct
import sys
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
BRANDING = ROOT / "platform/vita/branding"
FONT = ROOT / "ThirdParty/Fonts/CinzelDecorative/CinzelDecorative-Bold.ttf"
TITLE = "Captain Claw"
PICTURES = {
    "sce_sys/icon0.png": ("icon0.png", (128, 128)),
    "sce_sys/livearea/contents/bg.png": ("bg.png", (840, 500)),
    "sce_sys/livearea/contents/startup.png": ("startup.png", (280, 158)),
}


def make_pictures(art_zip):
    from PIL import Image, ImageChops, ImageDraw, ImageEnhance, ImageFilter, ImageFont

    archive = zipfile.ZipFile(art_zip)

    def load(name):
        return Image.open(io.BytesIO(archive.read(name)))

    def cut_out(im):
        """The figure without its white background."""
        im = im.convert("RGB")
        p = Image.new("RGB", (im.width + 2, im.height + 2), "white")
        p.paste(im, (1, 1))
        key = (255, 0, 254)
        for xy in [(0, 0), (p.width - 1, 0), (0, p.height - 1), (p.width - 1, p.height - 1)]:
            if p.getpixel(xy) != key:
                ImageDraw.floodfill(p, xy, key, thresh=60)
        # white areas closed in by the figure (between the arm and the hat)
        for y in range(0, p.height, 6):
            for x in range(0, p.width, 6):
                if p.getpixel((x, y)) != key and min(p.getpixel((x, y))) >= 250:
                    t = p.copy()
                    ImageDraw.floodfill(t, (x, y), key, thresh=24)
                    changed = ImageChops.difference(t, p).convert("L").point(lambda v: 1 if v else 0)
                    if sum(changed.getdata()) > 500:
                        p = t
        mask = Image.new("L", p.size)
        mask.putdata([0 if c == key else 255 for c in p.getdata()])
        mask = mask.crop((1, 1, im.width + 1, im.height + 1))
        im.putalpha(mask.filter(ImageFilter.MinFilter(3)).filter(ImageFilter.GaussianBlur(0.8)))
        return im

    def gold(alpha):
        w, h = alpha.size
        g = Image.new("RGB", (1, h))
        for y in range(h):
            t = y / max(1, h - 1)
            g.putpixel((0, y), tuple(int(a + (b - a) * t) for a, b in zip((255, 232, 140), (214, 140, 38))))
        g = g.resize((w, h))
        g.putalpha(alpha)
        return g

    def outlined(alpha, pad, edge, blur):
        """Gold, with a dark edge and a soft shadow."""
        a = Image.new("L", (alpha.width + 2 * pad, alpha.height + 2 * pad))
        a.paste(alpha, (pad, pad))
        e = a
        for _ in range(edge):
            e = e.filter(ImageFilter.MaxFilter(3))
        base = Image.new("RGBA", a.size, (0, 0, 0, 0))
        base.paste((0, 0, 0, 255), (0, 0), ImageChops.offset(e, 3, 4).filter(ImageFilter.GaussianBlur(blur)))
        dark = Image.new("RGBA", a.size, (30, 12, 4, 255))
        dark.putalpha(e)
        return Image.alpha_composite(Image.alpha_composite(base, dark), gold(a))

    def logo(width):
        l = load("BWCLAW.JPG").convert("L").crop((115, 85, 595, 390))
        a = l.point(lambda v: 255 if v < 60 else 0 if v > 125 else int(255 * (125 - v) / 65))
        return outlined(a.resize((width, round(a.height * width / a.width)), Image.LANCZOS), 12, 2, 3)

    def text(s, size):
        f = ImageFont.truetype(str(FONT), size)
        b = f.getbbox(s)
        a = Image.new("L", (b[2] - b[0] + 4, b[3] - b[1] + 4))
        ImageDraw.Draw(a).text((2 - b[0], 2 - b[1]), s, font=f, fill=255)
        return outlined(a, 10, 2, 3)

    def skull():
        k = load("SWORDS.JPG").convert("L").point(lambda v: 255 - v)
        return k.crop(k.point(lambda v: 255 if v > 128 else 0).getbbox())

    def cover(im, w, h, cx=0.5, cy=0.5):
        k = max(w / im.width, h / im.height)
        im = im.resize((round(im.width * k) + 1, round(im.height * k) + 1), Image.LANCZOS)
        x, y = int((im.width - w) * cx), int((im.height - h) * cy)
        return im.crop((x, y, x + w, y + h))

    def shade(im, f):
        return ImageEnhance.Brightness(im).enhance(f)

    def vignette(im, s):
        w, h = im.size
        m = Image.new("L", (w, h), 0)
        ImageDraw.Draw(m).ellipse((-w * 0.12, -h * 0.18, w * 1.12, h * 1.18), fill=255)
        return Image.composite(im, shade(im, 1 - s), m.filter(ImageFilter.GaussianBlur(min(w, h) * 0.16)))

    def put(bg, fg, x, y, shadow=False):
        if shadow:
            a = fg.getchannel("A").filter(ImageFilter.GaussianBlur(5)).point(lambda v: int(v * 0.7))
            bg.paste((0, 0, 0), (x + 5, y + 6), a)
        bg.paste(fg, (x, y), fg)

    def save(im, name):
        # The Vita wants 8-bit pictures with a palette of 256 colours.
        q = im.convert("RGB").quantize(256, method=Image.MEDIANCUT, dither=Image.FLOYDSTEINBERG)
        q.putpalette((q.getpalette() + [0] * 768)[:768])
        q.save(BRANDING / name, optimize=False, bits=8)
        print("made", (BRANDING / name).relative_to(ROOT))

    BRANDING.mkdir(parents=True, exist_ok=True)
    sea_map = load("FULLMAP.JPG").convert("RGB")
    flag = skull()

    icon = vignette(shade(cover(sea_map.crop((20, 200, 320, 470)), 512, 512), 0.55), 0.55)
    s = outlined(flag.resize((400, round(flag.height * 400 / flag.width)), Image.LANCZOS), 20, 5, 8)
    put(icon, s, (512 - s.width) // 2, (512 - s.height) // 2)
    save(icon.resize((128, 128), Image.LANCZOS).filter(ImageFilter.UnsharpMask(1, 50, 2)), "icon0.png")

    bg = vignette(shade(cover(sea_map, 840, 500, 0.5, 0.4), 0.5), 0.6)
    claw = cut_out(load("CLAW.JPG"))
    claw = claw.resize((round(claw.width * 0.86), round(claw.height * 0.86)), Image.LANCZOS)
    put(bg, claw, -24, 500 - claw.height, shadow=True)
    name, title = logo(262), text("Captain", 36)
    put(bg, title, 694 - title.width // 2, 22)
    put(bg, name, 694 - name.width // 2, 22 + title.height - 20)
    save(bg, "bg.png")

    start = vignette(shade(cover(sea_map.crop((0, 150, 420, 387)), 280, 158), 0.62), 0.5)
    s = outlined(flag.resize((round(flag.width * 118 / flag.height), 118), Image.LANCZOS), 10, 2, 3)
    put(start, s, 140 - s.width // 2, 79 - s.height // 2)
    ImageDraw.Draw(start).rectangle((0, 0, 279, 157), outline=(226, 164, 62), width=3)
    save(start, "startup.png")


def set_title(sfo, title):
    """param.sfo with another TITLE and STITLE. The app ID stays the same."""
    d = bytearray(sfo)
    magic, _, keys, data, count = struct.unpack_from("<4sIIII", d, 0)
    if magic != b"\0PSF":
        raise ValueError("not a param.sfo")
    value = title.encode() + b"\0"
    for i in range(count):
        entry = 20 + 16 * i
        key_at, _, _, room, value_at = struct.unpack_from("<HHIII", d, entry)
        key = bytes(d[keys + key_at:d.index(b"\0", keys + key_at)]).decode()
        if key in ("TITLE", "STITLE"):
            if len(value) > room:
                raise ValueError("the name is too long for " + key)
            d[data + value_at:data + value_at + room] = value.ljust(room, b"\0")
            struct.pack_into("<I", d, entry + 4, len(value))
    return bytes(d)


def check_picture(png, name, size):
    if png[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">IIBB", png[16:26]) != (*size, 8, 3):
        raise ValueError(f"{name} must be a {size[0]}x{size[1]} 8-bit PNG with a palette")


def make_vpk(source, target):
    if pathlib.Path(source).resolve() == pathlib.Path(target).resolve():
        raise ValueError("write to another file than the one being read")
    new = {}
    for path, (name, size) in PICTURES.items():
        new[path] = (BRANDING / name).read_bytes()
        check_picture(new[path], name, size)
    # Written beside the target and moved at the end: a full disk cannot leave
    # half a package behind.
    part = pathlib.Path(str(target) + ".part")
    try:
        with zipfile.ZipFile(source) as a, zipfile.ZipFile(part, "w") as b:
            missing = {*PICTURES, "sce_sys/param.sfo"} - set(a.namelist())
            if missing:
                raise ValueError("not a Vita package, it has no " + ", ".join(sorted(missing)))
            for info in a.infolist():
                content = new[info.filename] if info.filename in new else a.read(info)
                if info.filename == "sce_sys/param.sfo":
                    content = set_title(content, TITLE)
                entry = zipfile.ZipInfo(info.filename, info.date_time)
                entry.compress_type = info.compress_type
                entry.external_attr = info.external_attr
                b.writestr(entry, content)
        os.replace(part, target)
    finally:
        part.unlink(missing_ok=True)
    print("made", target)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    pictures = commands.add_parser("pictures", help="make the pictures from claw_art.zip")
    pictures.add_argument("art_zip")
    vpk = commands.add_parser("vpk", help="put the pictures and the name in a .vpk")
    vpk.add_argument("source")
    vpk.add_argument("target")
    args = parser.parse_args()
    try:
        if args.command == "pictures":
            make_pictures(args.art_zip)
        else:
            make_vpk(args.source, args.target)
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
        sys.exit(f"vita_branding: {error}")


if __name__ == "__main__":
    main()
