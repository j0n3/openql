#!/usr/bin/env python3
"""olygfx.py - graphics for the Olympics showcase: 2560x1440 RGBA PNG overlays, OpenQL brand (v2, light look).

  olygfx.py build OUT_DIR            every caption, zone card, title card and end card (from captions.json)
  olygfx.py preview OUT_DIR STILL    the same PNGs over a still (jpg previews, for checking)

Brand: openql-broadcast assets/brand (system/README.md, system/tokens.json). Copied here in brand/:
Geist-VF.ttf, the plain OpenQL lockups (make_logos.lockup(..., tv=False): openql.svg for light grounds,
openql-white.svg for dark grounds) and their 4096 px PNGs (rsvg-convert).
Rules followed: logo files only (never retyped or recoloured); Geist only (600 titles with tight tracking,
500 labels, 400 text, tabular numbers); colours from tokens (hud-plate, text, muted, accent, on-accent);
blue only inside the logo; radius 4 px; no slants, gradients, shadows or glows; sentence case.
Captions are the event table of fork-build d99743d9 (titles/briefs unchanged at a2d51397), grouped by zone.
"""
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
BRAND = os.path.join(HERE, "brand")
W, H = 2560, 1440
# tokens.json (OpenQL v2)
TEXT = (10, 10, 10)          # text      #0a0a0a
MUTED = (85, 85, 85)         # muted     #555555
ACCENT = (23, 23, 23)        # accent    #171717
ON_ACCENT = (250, 250, 250)  # on-accent #fafafa
PLATE = (242, 242, 242)      # hud-plate #f2f2f2, slightly see-through on air
PLATE_A = 236
R = 4                        # radius-md 4 px
M = 128                      # outer margin

_fonts = {}


def F(weight, size):
    key = (weight, int(size))
    if key not in _fonts:
        f = ImageFont.truetype(os.path.join(BRAND, "Geist-VF.ttf"), int(size))
        f.set_variation_by_axes([weight])
        _fonts[key] = f
    return _fonts[key]


def tw(s, f, tr=0.0):
    return f.getlength(s) + tr * f.size * max(0, len(s) - 1)


def text(d, x, y, s, f, fill, tr=0.0, features=None):
    """s with its baseline at y; tracking tr in em (negative = tight), kerning kept via prefix advances"""
    if not tr:
        d.text((x, y), s, font=f, fill=fill, anchor="ls", features=features)
        return
    for i, ch in enumerate(s):
        d.text((x + f.getlength(s[:i]) + tr * f.size * i, y), ch, font=f, fill=fill, anchor="ls", features=features)


def plate(d, box):
    d.rounded_rectangle(box, radius=R, fill=(*PLATE, PLATE_A))


def logo(width, white=True):
    im = Image.open(os.path.join(BRAND, "openql-white_4096.png" if white else "openql_4096.png")).convert("RGBA")
    im = im.crop(im.getbbox())
    return im.resize((int(width), round(width * im.height / im.width)), Image.LANCZOS)


TIGHT = -0.02


def caption(c):
    """lower-left plate: zone label, event title + console name tag, one-line rule"""
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    fl, ft, fr, fc = F(500, 36), F(600, 92), F(400, 48), F(500, 34)
    title, rule, cmd, zone = c["title"], c["rule"], c["name"], c["zone"]
    pad, gap = 44, 30
    tag_w, tag_h = tw(cmd, fc) + 2 * 18, 54
    w = max(tw(title, ft, TIGHT) + 28 + tag_w, tw(rule, fr), tw(zone, fl)) + 2 * pad
    h = pad + 36 + 26 + 92 + gap + 48 + pad - 6
    x0, y1 = M, H - M
    y0 = y1 - h
    plate(d, (x0, y0, x0 + w, y1))
    x = x0 + pad
    yl = y0 + pad + 30
    yt = yl + 26 + 84
    yr = yt + gap + 48
    text(d, x, yl, zone, fl, MUTED)
    text(d, x, yt, title, ft, TEXT, TIGHT)
    tx = x + tw(title, ft, TIGHT) + 28
    ty = yt - 33 - tag_h / 2
    d.rounded_rectangle((tx, ty, tx + tag_w, ty + tag_h), radius=R, fill=ACCENT)
    text(d, tx + 18, ty + tag_h / 2 + 12, cmd, fc, ON_ACCENT)
    text(d, x, yr, rule, fr, TEXT)
    return img


def zone_card(z):
    """zone opener: number (tabular), zone name, sub line, on one plate at the left"""
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    fn, fz, fs = F(500, 52), F(600, 160), F(400, 56)
    pad = 56
    w = max(tw(z["name"], fz, TIGHT), tw(z.get("sub", ""), fs), tw(z["num"], fn)) + 2 * pad
    h = pad + 52 + 40 + 150 + 44 + 56 + pad
    x0, y0 = M, H // 2 - h // 2
    plate(d, (x0, y0, x0 + w, y0 + h))
    x = x0 + pad
    yn = y0 + pad + 40
    yz = yn + 40 + 150
    ys = yz + 44 + 50
    text(d, x, yn, z["num"], fn, MUTED, features=["tnum"])
    text(d, x, yz, z["name"], fz, TEXT, TIGHT)
    if z.get("sub"):
        text(d, x, ys, z["sub"], fs, MUTED)
    return img


def dim_layer(a=110):
    return Image.new("RGBA", (W, H), (*TEXT, a))      # flat near-black wash, no gradient


def title_card(c):
    """dark ground (flat wash over the video): white lockup, the film title, the sub line"""
    img = dim_layer()
    lg = logo(760)
    y = H // 2 - 380
    img.alpha_composite(lg, (W // 2 - lg.width // 2, y))
    d = ImageDraw.Draw(img)
    ft, fs = F(600, 230), F(400, 64)
    t, s = c["text"], c.get("sub", "")
    yt = y + lg.height + 120 + 170
    text(d, W / 2 - tw(t, ft, TIGHT) / 2, yt, t, ft, ON_ACCENT, TIGHT)
    text(d, W / 2 - tw(s, fs) / 2, yt + 140, s, fs, ON_ACCENT)
    return img


def end_card(c):
    """dark ground: the line, then the white lockup"""
    img = dim_layer(130)
    d = ImageDraw.Draw(img)
    fl = F(600, 120)
    s = c["text"]
    y = H // 2 - 60
    text(d, W / 2 - tw(s, fl, TIGHT) / 2, y, s, fl, ON_ACCENT, TIGHT)
    lg = logo(880)
    img.alpha_composite(lg, (W // 2 - lg.width // 2, y + 110))
    return img


KINDS = {"caption": caption, "zone": zone_card, "title": title_card, "end": end_card}


def load():
    return json.load(open(os.path.join(HERE, "captions.json")))


def build(out):
    os.makedirs(out, exist_ok=True)
    items = load()["items"]
    for it in items:
        KINDS[it["kind"]](it).save(os.path.join(out, it["id"] + ".png"), optimize=True)
    print(len(items), "png ->", out)


def preview(out, still):
    bg = Image.open(still).convert("RGBA").resize((W, H), Image.LANCZOS)
    pv = os.path.join(out, "preview")
    os.makedirs(pv, exist_ok=True)
    for it in load()["items"]:
        ov = Image.open(os.path.join(out, it["id"] + ".png"))
        Image.alpha_composite(bg, ov).convert("RGB").save(os.path.join(pv, it["id"] + ".jpg"), quality=88)


if __name__ == "__main__":
    if sys.argv[1] == "build":
        build(sys.argv[2])
    elif sys.argv[1] == "preview":
        preview(sys.argv[2], sys.argv[3])
