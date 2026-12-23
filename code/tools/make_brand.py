"""Write the OpenQL brand files of the client from the mark and the Geist font.

The look is the light theme of openql.net: the blue app tile with the white
mark, the word OpenQL in Geist SemiBold, near-black on light grey. Text is drawn
as outlines, so the logos look the same where Geist is not installed.

Run it from the repository root after changing the mark or the font:

    python3 code/tools/make_brand.py

It needs fontTools and Pillow, and ImageMagick with librsvg (`magick`) to turn
the SVGs into PNGs. It writes:

- misc/brand/openql.svg: the logo for light grounds, and its PNG for the
  menus in content/pak01/gfx/openql/openql.png
- misc/brand/openql-white.svg: the same for dark grounds, its PNG for the menus
  of the dark look in content/pak01/gfx/openql/openql-dark.png, and its PNG for
  the startup splash in content/pak01/gfx/openql/openql-white.png (1024x320 with
  a transparent margin, the size of the splash's old logo)
- misc/brand/openql-icon.svg: the app tile alone
- content/pak01/fonts/Geist-Medium.ttf and Geist-SemiBold.ttf: static
  instances of misc/brand/fonts/Geist-VF.ttf (the engine's font renderer does
  not read variable fonts), with the licence next to them
- misc/openql.png, misc/quakelive.ico, the macOS app icon set and
  code/sdl/sdl_icon.h: the app and window icons
"""

import io
import shutil
import subprocess
from pathlib import Path

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
FONT = ROOT / "misc/brand/fonts/Geist-VF.ttf"
LICENCE = ROOT / "misc/brand/fonts/Geist-OFL.txt"
BRAND = ROOT / "misc/brand"
GFX = ROOT / "content/pak01/gfx/openql"
FONTS = ROOT / "content/pak01/fonts"
APPICONS = ROOT / "misc/xcode/ioquake3/Images.xcassets/AppIcon.appiconset"

# The mark on a 111 x 147 grid: two arms cut at 45 degrees and the blade between them.
MARK = ("M42 2 0 40v34l46 46v-20L21 72V42zM69 2l42 38v34l-46 46v-20l25-28V42z"
        "M55.5 56 64 82l-2 38-6.5 26-6.5-26-2-38z")
MARK_W, MARK_H = 111, 147

# The tile of the app icon, top to bottom, as openql.net draws it. Logos only:
# white on #309bff is 2.9:1, too little for small text.
BLUE = ("#5cb7ff", "#309bff", "#0b6dc9")

INK_LIGHT_GROUND = "#0a0a0a"
INK_DARK_GROUND = "#fafafa"


def instance(weight):
    # keep the source's timestamp, so that running the script again writes the same bytes
    return instancer.instantiateVariableFont(TTFont(FONT, recalcTimestamp=False), {"wght": weight})


def text_path(text, size, weight, tracking=-0.025):
    """Outline of a line of text at a font size, its origin on the baseline, and its width."""
    font = instance(weight)
    scale = size / font["head"].unitsPerEm
    cmap, glyphs, metrics = font.getBestCmap(), font.getGlyphSet(), font["hmtx"].metrics
    pen = SVGPathPen(glyphs)
    x = 0.0
    for i, char in enumerate(text):
        name = cmap[ord(char)]
        glyphs[name].draw(TransformPen(pen, (scale, 0, 0, -scale, x, 0)))
        x += metrics[name][0] * scale + (tracking * size if i < len(text) - 1 else 0)
    return pen.getCommands(), x


def tile(size, ident):
    """The app icon: a rounded tile with a light top, a dark foot, and the white mark."""
    top, middle, bottom = BLUE
    h = size * 0.58
    s = h / MARK_H
    x, y = (size - MARK_W * s) / 2, (size - h) / 2
    r = size * 0.25
    return f"""<defs>
<linearGradient id="{ident}f" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="{top}"/><stop offset=".46" stop-color="{middle}"/><stop offset="1" stop-color="{bottom}"/></linearGradient>
<linearGradient id="{ident}g" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".3"/><stop offset=".5" stop-color="#fff" stop-opacity="0"/><stop offset=".62" stop-color="#000" stop-opacity="0"/><stop offset="1" stop-color="#000" stop-opacity=".22"/></linearGradient>
</defs>
<rect width="{size}" height="{size}" rx="{r:g}" fill="url(#{ident}f)"/>
<rect width="{size}" height="{size}" rx="{r:g}" fill="url(#{ident}g)"/>
<rect x=".75" y=".75" width="{size - 1.5:g}" height="{size - 1.5:g}" rx="{r - .75:g}" fill="none" stroke="#fff" stroke-opacity=".18" stroke-width="1.5"/>
<rect x=".25" y=".25" width="{size - .5:g}" height="{size - .5:g}" rx="{r - .25:g}" fill="none" stroke="#000" stroke-opacity=".25" stroke-width=".5"/>
<path transform="translate({x:.3f} {y + size / 64:.3f}) scale({s:.5f})" d="{MARK}" fill="#000" fill-opacity=".35"/>
<path transform="translate({x:.3f} {y:.3f}) scale({s:.5f})" d="{MARK}" fill="#fff"/>"""


def icon():
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64" role="img" aria-label="OpenQL">\n'
            f"{tile(64, 't')}\n</svg>\n")


def wordmark(ink):
    """Tile and the word OpenQL on one baseline, without the TV badge of the broadcast."""
    size, gap = 64, 18
    words, width = text_path("OpenQL", 46, 600, -0.03)
    total = round(size + gap + width + 2)
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {total} {size}" width="{total}" height="{size}" role="img" aria-label="OpenQL">\n'
            f"{tile(size, 'w')}\n"
            f'<g transform="translate({size + gap} 48)" fill="{ink}"><path d="{words}"/></g>\n</svg>\n')


def rasterize(svg_path, png_path, width):
    """SVG to PNG at a pixel width, through ImageMagick's librsvg delegate."""
    subprocess.run(["magick", "-background", "none", "-density", "384", f"rsvg:{svg_path}",
                    "-resize", f"{width}x", "-strip", f"png32:{png_path}"], check=True)


def rasterize_framed(svg_path, png_path, width, height, logo_width):
    """SVG to PNG, the logo logo_width pixels wide and centred on a transparent width x height canvas."""
    subprocess.run(["magick", "-background", "none", "-density", "384", f"rsvg:{svg_path}",
                    "-resize", f"{logo_width}x", "-gravity", "center", "-extent", f"{width}x{height}",
                    "-strip", f"png32:{png_path}"], check=True)


def icon_image(size):
    """The tile at one pixel size, drawn straight at that size so small icons stay sharp."""
    out = subprocess.run(["magick", "-background", "none", "-density", str(72 * size / 64),
                          f"rsvg:{BRAND / 'openql-icon.svg'}", "-resize", f"{size}x{size}!", "png32:-"],
                         check=True, capture_output=True).stdout
    return Image.open(io.BytesIO(out)).convert("RGBA")


def sdl_icon_header(image):
    rows = []
    data = image.tobytes()
    for i in range(0, len(data), 32):
        rows.append('    "' + "".join(f"\\{b:03o}" for b in data[i:i + 32]) + '"')
    w, h = image.size
    return ("\n"
            "static const struct {\n"
            "    unsigned int width;\n"
            "    unsigned int height;\n"
            "    unsigned int bytes_per_pixel;\n"
            f"    unsigned char pixel_data[{w} * {h} * 4 + 1];\n"
            "} CLIENT_WINDOW_ICON = {\n"
            f"    {w},\n"
            f"    {h},\n"
            "    4,\n" + "\n".join(rows) + "\n};\n")


def main():
    GFX.mkdir(parents=True, exist_ok=True)
    logos = {
        "openql-icon": icon(),
        "openql": wordmark(INK_LIGHT_GROUND),
        "openql-white": wordmark(INK_DARK_GROUND),
    }
    for name, svg in logos.items():
        (BRAND / f"{name}.svg").write_text(svg)
        print(f"misc/brand/{name}.svg")
    # the engine draws PNGs: the menus' logo, 1024 pixels wide
    rasterize(BRAND / "openql.svg", GFX / "openql.png", 1024)
    print("content/pak01/gfx/openql/openql.png")
    # the dark look's menus (the default), the same width
    rasterize(BRAND / "openql-white.svg", GFX / "openql-dark.png", 1024)
    print("content/pak01/gfx/openql/openql-dark.png")
    # the startup splashes draw it on a near-black ground, 1024x320 with its own margin
    rasterize_framed(BRAND / "openql-white.svg", GFX / "openql-white.png", 1024, 320, 860)
    print("content/pak01/gfx/openql/openql-white.png")

    for weight, style in ((500, "Medium"), (600, "SemiBold")):
        font = instance(weight)
        font["name"].setName(f"Geist {style}", 4, 3, 1, 0x409)
        font["name"].setName(style, 2, 3, 1, 0x409)
        font["OS/2"].usWeightClass = weight
        path = FONTS / f"Geist-{style}.ttf"
        font.save(path)
        print(path.relative_to(ROOT))
    shutil.copyfile(LICENCE, FONTS / "Geist-OFL.txt")

    icon_image(256).save(ROOT / "misc/openql.png", optimize=True)
    icon_image(256).save(ROOT / "misc/quakelive.ico", sizes=[(16, 16), (32, 32), (48, 48), (256, 256)])
    for base in (16, 32, 128, 256, 512):
        icon_image(base).save(APPICONS / f"icon_{base}x{base}.png", optimize=True)
        icon_image(base * 2).save(APPICONS / f"icon_{base}x{base}@2x.png", optimize=True)
    (ROOT / "code/sdl/sdl_icon.h").write_text(sdl_icon_header(icon_image(32)))
    print("app icons")


if __name__ == "__main__":
    main()
