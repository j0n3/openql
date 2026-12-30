"""R-06: the stadium's surface images, generated (no stock art in them).

Until R-06 the coloured surfaces were the stock white image tinted with
"rgbGen const". Two settings of the competitive preset (Steam Quake Live's
j.cfg: opengl1, r_vertexLight 1, r_picmip 10) undo that:
- r_vertexLight 1 collapses every opaque shader to one stage
  (VertexLightingCollapse, tr_shader.c in both renderers): it keeps the best
  image stage and replaces its rgbGen with the vertex light, so a white image
  with a const tint comes out white times the light: grey.
- r_picmip 10 shrinks every image without nopicmip by 2^10, to 1 pixel:
  its average colour, no detail.
So the colour lives in the image (rgbGen identity, which the collapse keeps
as the chosen image times the light, the same as image times lightmap), and
every image here is nopicmip (they are few and small). The detail is low
contrast grain, weave or paint, centred on the old tint, so the average and
with it the look under opengl2 / preset-ultra stays as it was.

Every image is tileable and deterministic (fixed seeds), written as an
uncompressed 24-bit TGA. Pure Python: about a second for the set.
"""
import math
import random


def _wrap_noise(size, cells, seed):
    """Tileable value noise in [-1, 1]: a cells x cells grid of random values,
    smoothly interpolated, wrapping at the edges."""
    rnd = random.Random(seed)
    grid = [[rnd.uniform(-1, 1) for _ in range(cells)] for _ in range(cells)]
    out = [0.0] * (size * size)
    step = cells / size
    for y in range(size):
        gy = y * step
        y0 = int(gy) % cells
        y1 = (y0 + 1) % cells
        fy = gy - int(gy)
        fy = fy * fy * (3 - 2 * fy)
        r0, r1 = grid[y0], grid[y1]
        row = y * size
        for x in range(size):
            gx = x * step
            x0 = int(gx) % cells
            x1 = (x0 + 1) % cells
            fx = gx - int(gx)
            fx = fx * fx * (3 - 2 * fx)
            a = r0[x0] + (r0[x1] - r0[x0]) * fx
            b = r1[x0] + (r1[x1] - r1[x0]) * fx
            out[row + x] = a + (b - a) * fy
    return out


def _fbm(size, seed, octaves):
    """Sum of noise octaves: ((cells, weight), ...)."""
    out = [0.0] * (size * size)
    for i, (cells, w) in enumerate(octaves):
        n = _wrap_noise(size, min(cells, size), seed * 31 + i)
        for k in range(size * size):
            out[k] += n[k] * w
    return out


def _white(size, seed):
    rnd = random.Random(seed)
    return [rnd.uniform(-1, 1) for _ in range(size * size)]


def _shade(rgb, size, factor):
    """Pixels: the tint times factor[k] (1 = the tint), clamped to [0, 1]."""
    return [tuple(min(1.0, max(0.0, c * f)) for c in rgb) for f in factor]


def _combine(*layers):
    """1 + the sum of the layers (each a list of signed variations)."""
    n = len(layers[0])
    return [1.0 + sum(l[k] for l in layers) for k in range(n)]


def _scaled(values, amount):
    return [v * amount for v in values]


def rubber(rgb, size=256, seed=1):
    """A running track: EPDM granules (one to two pixel flecks, darker and
    lighter) over a faint mottle."""
    mottle = _scaled(_fbm(size, seed, ((8, 0.6), (32, 0.4))), 0.05)
    rnd = random.Random(seed + 7)
    flecks = [0.0] * (size * size)
    for _ in range(size * size // 9):
        x, y = rnd.randrange(size), rnd.randrange(size)
        v = rnd.choice((-0.22, -0.16, 0.14, 0.2))
        for dx, dy in ((0, 0), (1, 0), (0, 1)) if rnd.random() < 0.4 else ((0, 0),):
            flecks[((y + dy) % size) * size + (x + dx) % size] = v
    fine = _scaled(_white(size, seed + 3), 0.04)
    return _shade(rgb, size, _combine(mottle, flecks, fine))


def sand(rgb, size=256, seed=2):
    """Sand: strong grain, a few dark grains, soft ripples."""
    ripples = _scaled(_fbm(size, seed, ((4, 0.5), (16, 0.5))), 0.07)
    grain = _scaled(_white(size, seed + 1), 0.12)
    rnd = random.Random(seed + 5)
    dark = [(-0.25 if rnd.random() < 0.03 else 0.0) for _ in range(size * size)]
    return _shade(rgb, size, _combine(ripples, grain, dark))


def paint(rgb, size=128, seed=3, wear=0.04, grain=0.035, streak=0.0):
    """Paint on metal or concrete: a faint grain, optional horizontal brush
    streaks and a few worn specks."""
    layers = [_scaled(_white(size, seed), grain), _scaled(_fbm(size, seed + 1, ((4, 0.6), (16, 0.4))), 0.03)]
    if streak:
        rnd = random.Random(seed + 2)
        rows = [rnd.uniform(-1, 1) for _ in range(size)]
        layers.append([rows[k // size] * streak for k in range(size * size)])
    rnd = random.Random(seed + 4)
    layers.append([(-0.18 if rnd.random() < wear * 0.1 else 0.0) for _ in range(size * size)])
    return _shade(rgb, size, _combine(*layers))


def weave(rgb, size=256, seed=4, period=4, depth=0.09):
    """Cloth: an over-under weave (threads period pixels wide), thread
    noise and a soft mottle. Flags and the canopy."""
    rnd = random.Random(seed)
    thread_x = [rnd.uniform(-1, 1) for _ in range(size // period + 1)]
    thread_y = [rnd.uniform(-1, 1) for _ in range(size // period + 1)]
    mottle = _fbm(size, seed + 1, ((4, 0.6), (16, 0.4)))
    out = []
    for y in range(size):
        cy, py = y // period, (y % period + 0.5) / period
        for x in range(size):
            cx, px = x // period, (x % period + 0.5) / period
            over = (cx + cy) % 2 == 0  # which thread is on top in this cell
            t = px if over else py     # across the top thread
            ridge = math.sin(t * math.pi)  # its round profile: bright middle, dark edges
            thread = thread_x[cx] if over else thread_y[cy]
            out.append(1.0 + depth * (ridge - 0.64) * 1.6 + 0.025 * thread + 0.03 * mottle[y * size + x])
    return _shade(rgb, size, out)


def ice(rgb, size=256, seed=5):
    """Ice: cloudy, with fine bright scratches."""
    clouds = _scaled(_fbm(size, seed, ((4, 0.5), (16, 0.35), (64, 0.15))), 0.06)
    scratches = [0.0] * (size * size)
    rnd = random.Random(seed + 1)
    for _ in range(40):
        x, y = rnd.uniform(0, size), rnd.uniform(0, size)
        a = rnd.uniform(0, math.pi)
        length = rnd.uniform(size * 0.1, size * 0.5)
        for i in range(int(length)):
            px, py = int(x + math.cos(a) * i) % size, int(y + math.sin(a) * i) % size
            scratches[py * size + px] = 0.08
    return _shade(rgb, size, _combine(clouds, scratches))


def tread(rgb, size=128, seed=6, cell=16):
    """A teleporter pad: diamond tread plate (raised bars catching light,
    alternating direction). No rim: the image is world aligned and the pads
    (96 units) are not a whole number of tiles (64 units at scale 0.5)."""
    grain = _white(size, seed)
    out = []
    for y in range(size):
        for x in range(size):
            cx, cy = x // cell, y // cell
            u, v = (x % cell) / cell - 0.5, (y % cell) / cell - 0.5
            if (cx + cy) % 2:
                u, v = v, u
            bar = 1.0 - min(1.0, abs(u + v) * 4.0 + abs(u - v) * 0.9)  # a short diagonal bar
            out.append(1.0 + 0.12 * (bar - 0.2) + 0.03 * grain[y * size + x])
    return _shade(rgb, size, out)


def lamp_panel(rgb, size=128, seed=7, cells=4):
    """The tunnel's lamp panel: a grid of bright diffuser cells in a darker frame."""
    noise = _white(size, seed)
    out = []
    c = size // cells
    for y in range(size):
        for x in range(size):
            u, v = x % c, y % c
            frame = min(u, v, c - 1 - u, c - 1 - v) < 2
            f = 0.55 if frame else 1.0 - 0.06 * (abs(u - c / 2) + abs(v - c / 2)) / c
            out.append(f + 0.01 * noise[y * size + x])
    return _shade(rgb, size, out)


def chevron(floor_rgb, mark_rgb, size=128, seed=8):
    """The slide lap's chevron, as write_chevron_tga drew it (a ">" pointing
    to +s on the floor's charcoal), now with the floor's grain and the paint's."""
    floor = paint(floor_rgb, size, seed, wear=0.0, grain=0.04)
    mark = paint(mark_rgb, size, seed + 1, wear=0.08, grain=0.03)
    out = []
    for y in range(size):
        centre = size * 0.25 + (size / 2 - abs(y + 0.5 - size / 2)) * 0.75  # the ">" at this row
        for x in range(size):
            k = y * size + x
            inside = centre <= x + 0.5 <= centre + size * 0.22 and size * 0.1 <= y < size * 0.9
            out.append(mark[k] if inside else floor[k])
    return out


def bullseye(colours, outside, ring_px, size=1024, seed=9):
    """O-54: the trampoline target, one image for the whole paved square: a
    disc of len(colours) rings ring_px pixels wide (colours[0] the middle
    one), centred, on outside beyond the last ring. The edges are anti-aliased
    (each pixel near a ring's edge is the two colours mixed by how much of it
    lies inside), and everything has the faint grain and mottle of paint on
    concrete, so the paint looks like it lies on the paving. No per-pixel
    noise: at this size it would not compress (900 KB in the pk3 against
    about 300 KB), and the mottle down to 8 pixels is grain enough."""
    layers = _combine(_scaled(_fbm(size, seed, ((8, 0.4), (32, 0.3), (128, 0.3))), 0.06))
    cols = list(colours) + [outside]
    last = len(colours)
    c = size / 2
    out = []
    for y in range(size):
        dy = y + 0.5 - c
        for x in range(size):
            dx = x + 0.5 - c
            r = math.sqrt(dx * dx + dy * dy) / ring_px  # in rings
            edge = min(last, max(1, int(r + 0.5)))      # the nearest ring edge
            t = (r - edge) * ring_px + 0.5              # how much of the pixel lies outside it
            t = 0.0 if t < 0 else 1.0 if t > 1 else t
            a, b = cols[edge - 1], cols[edge]
            f = layers[y * size + x]
            out.append(tuple(min(1.0, max(0.0, (a[i] + (b[i] - a[i]) * t) * f)) for i in range(3)))
    return out


def write(path, pixels):
    """pixels: size*size (r, g, b) floats in [0, 1], first row at the bottom
    (the TGA default origin)."""
    size = int(round(len(pixels) ** 0.5))
    assert size * size == len(pixels)
    header = bytes([0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, size & 255, size >> 8, size & 255, size >> 8, 24, 0])
    body = bytearray()
    for r, g, b in pixels:
        body += bytes((int(b * 255 + 0.5), int(g * 255 + 0.5), int(r * 255 + 0.5)))
    with open(path, "wb") as f:
        f.write(header + bytes(body))
