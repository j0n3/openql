# OpenQL brand

The client uses the dark look of openql.net: the blue app tile with the white mark, the word OpenQL in Geist, light type on near-black and dark grey panels. `seta ui_look light` gives the site's light look instead, near-black type on light grey and white.

`python3 code/tools/make_brand.py` writes every brand file from the mark and `fonts/Geist-VF.ttf`:

- `openql.svg`, the logo for light grounds, and its PNG `content/pak01/gfx/openql/openql.png`, which the menus of the light look show;
- `openql-white.svg`, the same logo for dark grounds, with its PNGs `content/pak01/gfx/openql/openql-dark.png` for the menus of the dark look and `openql-white.png` (1024x320, with a margin) for the startup splash;
- `openql-icon.svg`, the app tile, from which come `misc/openql.png`, `misc/quakelive.ico`, the macOS app icon set and the window icon in `code/sdl/sdl_icon.h`;
- `content/pak01/fonts/Geist-Medium.ttf` (500) and `Geist-SemiBold.ttf` (600), static instances of the variable font, because the engine's font renderer does not read variable fonts.

Geist is under the SIL Open Font License; the licence is in `fonts/Geist-OFL.txt` and next to the fonts in pak01.

## Colours

The menus take these colours of openql.net: the dark column with `ui_look openql` (the default), the light one with `ui_look light`. The code is in `code/ui/ui_web.c`.

| Use | Light | Dark |
|---|---|---|
| Page | `#f2f2f2` | `#0a0a0a` |
| Panel | `#ffffff` | `#171717` |
| Raised, field | `#e8e8e8` | `#262626` |
| Line | `#d4d4d4` | `#ffffff1a` |
| Muted text | `#555555` | `#a1a1a1` |
| Text | `#0a0a0a` | `#fafafa` |
| Accent, with text on it | `#171717` / `#fafafa` | `#e5e5e5` / `#171717` |
| Destructive | `#e40014` | `#ff6568` |
| Warning | `#b54708` | |

- In the light look, parts drawn over pictures (the training cards, the stats' tiles, the crosshair preview) use the dark column.
- The blue of the tile (`#5cb7ff` to `#309bff` to `#0b6dc9`) is for the logos only: white on `#309bff` is 2.9:1, too little for text.
- Text reaches 4.5:1 on the ground it is drawn on.
- Weights 500 and 600, small radius, no slanted tags.
