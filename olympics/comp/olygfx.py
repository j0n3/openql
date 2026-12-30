#!/usr/bin/env python3
"""olygfx.py - graphics for the Olympics showcase: 2560x1440 RGBA PNG overlays.

  olygfx.py build OUT_DIR            every caption, zone title, title card and end card (from captions.json)
  olygfx.py preview OUT_DIR STILL    the same PNGs composited over a still (jpg previews, for checking)

Captions are the event table of fork-build d99743d9 (events-d99743d9.json: .title / .brief), grouped by zone.
Branding: lime #c0ff21, off-white #f6f7fa, near-black #0b0b0c, Barlow Regular/Bold (../../comp/assets).
The PNGs are full-frame (2560x1440) so oly_edit.py can blit them at 0,0 and animate alpha / a small slide.
"""
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ASSETS = os.path.join(HERE, "..", "..", "comp", "assets")
W, H = 2560, 1440
LIME = (192, 255, 33)
OFF = (246, 247, 250)
INK = (11, 11, 12)
M = 128                      # margin


def F(bold, size):
    return ImageFont.truetype(os.path.join(ASSETS, "Barlow-Bold.ttf" if bold else "Barlow-Regular.ttf"), int(size))


def tw(s, f, tr=0):
    return f.getlength(s) + tr * max(0, len(s) - 1)


def text(d, x, y, s, f, fill, tr=0):
    """draw s with its baseline at y; tracking tr px"""
    if not tr:
        d.text((x, y), s, font=f, fill=fill, anchor="ls")
        return
    for ch in s:
        d.text((x, y), ch, font=f, fill=fill, anchor="ls")
        x += f.getlength(ch) + tr


def scrim(img, box, alpha=150, blur=90):
    """soft dark pad behind text so it reads on bright grass and sky"""
    s = Image.new("L", img.size, 0)
    ImageDraw.Draw(s).rectangle(box, fill=alpha)
    s = s.filter(ImageFilter.GaussianBlur(blur))
    layer = Image.new("RGBA", img.size, (*INK, 0))
    layer.putalpha(s)
    return Image.alpha_composite(img, layer)


def shadow_text(img, draw_fn, radius=6, alpha=150):
    """draw_fn(draw, fill_override) twice: blurred dark copy, then the real one"""
    sh = Image.new("RGBA", img.size, (0, 0, 0, 0))
    draw_fn(ImageDraw.Draw(sh), (0, 0, 0, alpha))
    sh = sh.filter(ImageFilter.GaussianBlur(radius))
    img = Image.alpha_composite(img, sh)
    draw_fn(ImageDraw.Draw(img), None)
    return img


def caption(c):
    """lower-left event caption: zone kicker, event title, one-line rule, the console name in a pill"""
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    fk, ft, fr, fp = F(True, 34), F(True, 96), F(False, 50), F(True, 32)
    kick = c["zone"].upper()
    title, rule, cmd = c["title"], c["rule"], c["name"]
    base = H - M - 8
    y_rule = base
    y_title = y_rule - 50 - 34
    y_kick = y_title - 96 - 22
    x = M + 34
    wmax = max(tw(title, ft) + 40 + tw(cmd, fp) + 56, tw(rule, fr), tw(kick, fk, 6))
    img = scrim(img, (M - 40, y_kick - 60, x + wmax + 60, base + 40), alpha=140, blur=70)
    d = ImageDraw.Draw(img)
    d.rectangle((M, y_kick - 36, M + 10, base + 12), fill=(*LIME, 255))          # accent bar

    def body(dd, ov):
        text(dd, x, y_kick, kick, fk, ov or (*LIME, 255), tr=6)
        text(dd, x, y_title, title, ft, ov or (*OFF, 255))
        text(dd, x, y_rule, rule, fr, ov or (*OFF, 235))
    img = shadow_text(img, body)
    d = ImageDraw.Draw(img)
    px = x + tw(title, ft) + 40
    ph, pw = 52, tw(cmd, fp) + 44
    py = y_title - 36 - ph / 2
    d.rounded_rectangle((px, py, px + pw, py + ph), radius=ph / 2, fill=(*INK, 190), outline=(*LIME, 255), width=3)
    text(d, px + 22, py + ph / 2 + 12, cmd, fp, (*LIME, 255))
    return img


def zone_title(z):
    """zone opener: number + name, large, left third; sub line below"""
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    fn, fz, fs = F(True, 64), F(True, 170), F(True, 56)
    x, y = M + 34, H // 2 + 60
    img = scrim(img, (M - 60, y - 280, x + max(tw(z["name"].upper(), fz, 4), tw(z.get("sub", ""), fs)) + 80, y + 150),
                alpha=175, blur=110)

    def body(dd, ov):
        text(dd, x, y - 190, z["num"], fn, ov or (*LIME, 255), tr=4)
        text(dd, x, y, z["name"].upper(), fz, ov or (*OFF, 255), tr=4)
        if z.get("sub"):
            text(dd, x, y + 90, z["sub"], fs, ov or (*OFF, 230))
    img = shadow_text(img, body, radius=8)
    ImageDraw.Draw(img).rectangle((M, y - 250, M + 12, y + 110), fill=(*LIME, 255))
    return img


def logo(width):
    im = Image.open(os.path.join(ASSETS, "overtake_4096.png")).convert("RGBA")
    bb = im.getbbox()
    im = im.crop(bb)
    return im.resize((int(width), int(width * im.height / im.width)), Image.LANCZOS)


def title_card(c):
    """centred: wordmark, OLYMPICS, sub line"""
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    img = scrim(img, (W // 2 - 900, H // 2 - 330, W // 2 + 900, H // 2 + 330), alpha=185, blur=160)
    lg = logo(760)
    fo, fs = F(True, 250), F(True, 64)
    word = c["text"].upper()
    ww = tw(word, fo, 24)
    ylg = H // 2 - 300
    sh = Image.new("RGBA", img.size, (0, 0, 0, 0))
    sh.paste(Image.new("RGBA", lg.size, (0, 0, 0, 160)), (W // 2 - lg.width // 2, ylg), lg)
    img = Image.alpha_composite(img, sh.filter(ImageFilter.GaussianBlur(8)))
    img.alpha_composite(lg, (W // 2 - lg.width // 2, ylg))

    def body(dd, ov):
        text(dd, W / 2 - ww / 2, H // 2 + 140, word, fo, ov or (*OFF, 255), tr=24)
        s = c.get("sub", "")
        text(dd, W / 2 - tw(s, fs) / 2, H // 2 + 250, s, fs, ov or (*LIME, 255))
    return shadow_text(img, body, radius=10)


def end_card(c):
    """'and more still coming...' + wordmark, centred"""
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    img = scrim(img, (W // 2 - 1000, H // 2 - 260, W // 2 + 1000, H // 2 + 300), alpha=165, blur=170)
    fl = F(True, 120)
    s = c["text"]
    lg = logo(900)

    def body(dd, ov):
        text(dd, W / 2 - tw(s, fl) / 2, H // 2 - 70, s, fl, ov or (*OFF, 255))
    img = shadow_text(img, body, radius=10)
    y = H // 2 + 20
    sh = Image.new("RGBA", img.size, (0, 0, 0, 0))
    sh.paste(Image.new("RGBA", lg.size, (0, 0, 0, 160)), (W // 2 - lg.width // 2, y), lg)
    img = Image.alpha_composite(img, sh.filter(ImageFilter.GaussianBlur(8)))
    img.alpha_composite(lg, (W // 2 - lg.width // 2, y))
    ImageDraw.Draw(img).rectangle((W // 2 - 90, H // 2 - 12, W // 2 + 90, H // 2 - 4), fill=(*LIME, 255))
    return img


KINDS = {"caption": caption, "zone": zone_title, "title": title_card, "end": end_card}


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
