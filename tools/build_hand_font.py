"""Builds fonts/LucasHand.otf from a handwriting sample (freeform rows).

    python3 tools/build_hand_font.py assets/handwriting/sample.png fonts/LucasHand.otf
"""
import sys, numpy as np, potrace
from PIL import Image, ImageDraw
from scipy import ndimage
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.t2CharStringPen import T2CharStringPen
from fontTools.pens.transformPen import TransformPen

SRC, OUT = sys.argv[1], sys.argv[2]
im = Image.open(SRC).convert("RGBA")
bg = Image.new("RGBA", im.size, (255, 255, 255, 255)); bg.alpha_composite(im)
A = np.array(bg.convert("L")) < 128
lab, n = ndimage.label(A)
objs = ndimage.find_objects(lab)

# (rowname, y-center range, characters in order)
ROWS = [("cap1", 0, 200, "ABCDEFGHIJK"), ("cap2", 200, 340, "LMNOPQRSTUV"[:0] + "LMNOPQRSTUV"),
        ("cap3", 340, 480, "XYZ"), ("low1", 480, 610, "abcdefghijklmnop"),
        ("low2", 610, 720, "qrstuvwxyz"), ("dig", 720, 900, "1234567890")]
# The sample has no W (L M N O P Q R S T U V / X Y Z), so row 2 is L..V without W
ROWS[1] = ("cap2", 200, 340, "LMNOPQRSTUV")

pieces = []  # (mask, y0, x0)
def crop(m, y0, x0):
    r = np.where(m.any(1))[0]; c = np.where(m.any(0))[0]
    return (m[r[0]:r[-1] + 1, c[0]:c[-1] + 1], y0 + r[0], x0 + c[0])
for i, sl in enumerate(objs):
    m = lab[sl] == i + 1
    if m.sum() < 8:
        continue
    ys, xs = sl
    if ys.start < 100 and ys.stop > 300:          # D's stem runs into N: split at y=212
        cut = 212 - ys.start
        pieces.append(crop(m[:cut], ys.start, xs.start))
        pieces.append(crop(m[cut:], 212, xs.start))
        continue
    pieces.append((m, ys.start, xs.start))

def bbox(p):
    m, y0, x0 = p
    r = np.where(m.any(1))[0]; c = np.where(m.any(0))[0]
    return y0 + r[0], y0 + r[-1] + 1, x0 + c[0], x0 + c[-1] + 1

glyphs = {}  # ch -> (bool array, top, left, row)
for name, ya, yb, chars in ROWS:
    ps = [p for p in pieces if ya <= (bbox(p)[0] + bbox(p)[1]) / 2 < yb]
    # merge pieces that overlap horizontally (i dot, k)
    ps.sort(key=lambda p: bbox(p)[2])
    groups = []
    for p in ps:
        b = bbox(p)
        if groups:
            g = groups[-1]
            gx1 = max(bbox(q)[3] for q in g)
            if b[2] < gx1 - 3:
                g.append(p); continue
        groups.append([p])
    assert len(groups) == len(chars), (name, len(groups), chars)
    for ch, g in zip(chars, groups):
        bs = [bbox(p) for p in g]
        t, bt, l, r = min(b[0] for b in bs), max(b[1] for b in bs), min(b[2] for b in bs), max(b[3] for b in bs)
        canvas = np.zeros((bt - t, r - l), bool)
        for m, y0, x0 in g:
            canvas[y0 - t:y0 - t + m.shape[0], x0 - l:x0 - l + m.shape[1]] |= m
        glyphs[ch] = [canvas, t, l, name]

DESC = set("gpqy")   # the sample's j is drawn like a J, on the line
# baseline per row = median bottom of glyphs without descenders
rowinfo = {}
for name, ya, yb, chars in ROWS:
    bots = [glyphs[c][1] + glyphs[c][0].shape[0] for c in chars if c not in DESC and c not in "Q"]
    rowinfo[name] = float(np.median(bots))

# Font scale: capitals' median height -> 700 units; lowercase: ascenders (b d h k l) -> 700;
# digits -> 690. Each row keeps its own baseline; non-descender glyphs sit on it.
def med_h(chars): return float(np.median([glyphs[c][0].shape[0] for c in chars]))
cap_h = med_h("ABEFHIKLMNRTXZ")
asc_h = med_h("bdhkl")
dig_h = med_h("1234567890")
scale = {"cap1": 700 / cap_h, "cap2": 700 / cap_h, "cap3": 700 / cap_h,
         "low1": 700 / asc_h, "low2": 700 / asc_h, "dig": 690 / dig_h}
xh_px = med_h("acemnorsuvwxz")
XH_UNITS = xh_px * 700 / med_h("bdhkl")
print("cap", cap_h, "asc", asc_h, "x-height", xh_px, "->", round(xh_px * scale["low1"]), "units", file=sys.stderr)

# W: the sample has none - use the M turned upside down
m = glyphs["M"]; glyphs["W"] = [m[0][::-1, :], m[1], m[2], m[3]]

THIN = 2  # px: the pen is thick for the letter size; thinning keeps holes in e, a, 8 open
def thinned(arr):
    lab2, n2 = ndimage.label(arr)
    out = np.zeros_like(arr)
    for k in range(1, n2 + 1):
        part = lab2 == k
        if part.sum() > 300:
            part = ndimage.binary_erosion(part, iterations=THIN, border_value=0)
        out |= part
    return out

def placed(ch):
    """bitmap, scale, bottom offset in font units (baseline = 0)."""
    arr, top, left, row = glyphs[ch]
    arr = thinned(arr)
    s = scale[row]
    bottom_px = top + arr.shape[0]
    if ch in DESC:
        y_off = XH_UNITS + 15 - arr.shape[0] * s       # top level with the small letters
    elif ch == "Q":
        y_off = max(min((rowinfo[row] - bottom_px) * s, 0), -60)
    else:
        y_off = 0.0                                    # sit on the baseline
    return arr, s, y_off

# ---- stand-ins for symbols the sample doesn't have, drawn with a round pen ----
PEN = 66  # stroke width in units, about the sample's
def drawn(strokes, dots=(), w=None):
    """strokes: lists of (x, y) in font units (y up); dots: (x, y, r). Returns bitmap at 1 px = 2 units."""
    k = 0.5
    pts = [p for s in strokes for p in s] + [(x, y) for x, y, r in dots]
    xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
    pad = PEN
    W = int((max(xs) - min(xs) + 2 * pad) * k) + 2; H = int((max(ys) - min(ys) + 2 * pad) * k) + 2
    img = Image.new("L", (W, H), 0); d = ImageDraw.Draw(img)
    tx = lambda x: (x - min(xs) + pad) * k
    ty = lambda y: (max(ys) + pad - y) * k
    for s in strokes:
        q = [(tx(x), ty(y)) for x, y in s]
        d.line(q, fill=255, width=int(PEN * k), joint="curve")
        for x, y in q: d.ellipse([x - PEN * k / 2, y - PEN * k / 2, x + PEN * k / 2, y + PEN * k / 2], fill=255)
    for x, y, r in dots:
        d.ellipse([tx(x) - r * k, ty(y) - r * k, tx(x) + r * k, ty(y) + r * k], fill=255)
    return np.array(img) > 127, 1 / k, min(ys) - pad

def arc(cx, cy, rx, ry, a0, a1, n=14, wob=0.0):
    import math, random
    rnd = random.Random(int(cx * 7 + cy))
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / n)) + rnd.uniform(-wob, wob),
             cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n)) + rnd.uniform(-wob, wob)) for i in range(n + 1)]

EXTRA = {
    "-": lambda: drawn([[(0, 300), (160, 312), (300, 296)]]),
    ".": lambda: drawn([], [(40, 40, 44)]),
    ",": lambda: drawn([[(50, 40), (30, -70)]], [(50, 45, 40)]),
    ":": lambda: drawn([], [(40, 40, 44), (44, 400, 44)]),
    "'": lambda: drawn([[(40, 700), (30, 520)]]),
    "/": lambda: drawn([[(0, -30), (150, 340), (330, 720)]]),
    "!": lambda: drawn([[(40, 700), (48, 400), (52, 220)]], [(55, 40, 44)]),
    "?": lambda: drawn([arc(150, 560, 150, 140, 160, -40, wob=6) + [(170, 330), (165, 220)]], [(165, 40, 44)]),
    "+": lambda: drawn([[(0, 300), (300, 310)], [(150, 150), (145, 460)]]),
    "=": lambda: drawn([[(0, 210), (300, 220)], [(0, 400), (300, 395)]]),
    "(": lambda: drawn([arc(260, 330, 220, 470, 115, 245, wob=5)]),
    ")": lambda: drawn([arc(0, 330, 220, 470, -65, 65, wob=5)]),
    "&": lambda: drawn([arc(160, 560, 110, 110, -60, 250, wob=5) + [(60, 410), (330, 0)],
                        [(60, 410)] + arc(170, 170, 160, 170, 140, 380, wob=5)[1:]]),
    "%": lambda: drawn([arc(90, 580, 80, 100, 0, 360, 16, 4), [(20, -20), (420, 720)],
                        arc(360, 110, 80, 100, 0, 360, 16, 4)]),
}

fb = FontBuilder(1000, isTTF=False)
order = [".notdef", "space"]
names = {" ": "space"}
cmap = {32: "space"}
charstrings, metrics = {}, {}
def empty(adv):
    p = T2CharStringPen(adv, None); return p.getCharString()
charstrings[".notdef"] = empty(500); metrics[".notdef"] = (500, 0)
charstrings["space"] = empty(300); metrics["space"] = (300, 0)

SIDE = 55
def add(ch, arr, s, y_off):
    gname = "uni%04X" % ord(ch)
    # trace at the bitmap's own resolution (keeps the wobble)
    bm = potrace.Bitmap(~arr[::-1, :])           # flip so +y is up (potracer traces False pixels)
    path = bm.trace(turdsize=4, alphamax=1.0, opttolerance=0.2)
    xs = np.where(arr.any(0))[0]
    width_u = (xs[-1] + 1) * s
    adv = int(round(width_u + 2 * SIDE))
    pen = T2CharStringPen(adv, None)
    tp = TransformPen(pen, (s, 0, 0, s, SIDE, y_off))
    for c in path:
        tp.moveTo((c.start_point.x, c.start_point.y))
        for seg in c.segments:
            if seg.is_corner:
                tp.lineTo((seg.c.x, seg.c.y)); tp.lineTo((seg.end_point.x, seg.end_point.y))
            else:
                tp.curveTo((seg.c1.x, seg.c1.y), (seg.c2.x, seg.c2.y), (seg.end_point.x, seg.end_point.y))
        tp.closePath()
    charstrings[gname] = pen.getCharString(); metrics[gname] = (adv, SIDE)
    order.append(gname); cmap[ord(ch)] = gname

for ch in sorted(glyphs):
    add(ch, *placed(ch))
for ch, f in EXTRA.items():
    arr, s, y0 = f(); add(ch, arr, s, y0)
# degree sign: the sample's o, small, raised
o = glyphs["o"]; arr = o[0]; s = 300 / arr.shape[0]
add("°", arr, s, 420)

fb.setupGlyphOrder(order)
fb.setupCharacterMap(cmap)
fb.setupCFF("LucasHand-Regular", {"FullName": "Lucas Hand"}, charstrings, {})
fb.setupHorizontalMetrics(metrics)
fb.setupHorizontalHeader(ascent=850, descent=-250)
fb.setupNameTable({"familyName": "Lucas Hand", "styleName": "Regular"})
fb.setupOS2(sTypoAscender=850, sTypoDescender=-250, usWinAscent=900, usWinDescent=300, sCapHeight=700, sxHeight=int(xh_px * scale["low1"]))
fb.setupPost()
fb.save(OUT)
print("saved", OUT, len(order) - 2, "glyphs", file=sys.stderr)
