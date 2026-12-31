"""art.py - the print on Knotz, drawn from code: short lengths of ship's rope, each tied with its own knot, one for each
thing the looper does. MIT, (c) 2026 GreasyCratez."""
import math


def _spline(pts, n=14):
    """Catmull-Rom through the points."""
    p = [pts[0]] + list(pts) + [pts[-1]]
    out = []
    for i in range(1, len(p) - 2):
        a, b, c, d = p[i - 1], p[i], p[i + 1], p[i + 2]
        for k in range(n):
            t = k / n
            out.append(tuple(.5 * (2 * b[j] + (c[j] - a[j]) * t + (2 * a[j] - 5 * b[j] + 4 * c[j] - d[j]) * t * t +
                                   (3 * b[j] - a[j] - 3 * c[j] + d[j]) * t * t * t) for j in (0, 1)))
    out.append(pts[-1])
    return out


def rope(d, pts, width, ink, core):
    """A laid rope along the points: a tar edge, a pale core and the slant of its strands."""
    line = _spline(pts)
    for wd, col in ((width, ink), (width - 4, core)):
        d.line(line, fill=col, width=int(wd), joint="curve")
        for x, y in (line[0], line[-1]):
            d.ellipse([x - wd / 2, y - wd / 2, x + wd / 2, y + wd / 2], fill=col)
    run = 0.0
    for i in range(1, len(line)):
        (x0, y0), (x1, y1) = line[i - 1], line[i]
        step = math.hypot(x1 - x0, y1 - y0)
        run += step
        if run >= width * .62 and step > 0:
            run = 0.0
            tx, ty = (x1 - x0) / step, (y1 - y0) / step
            r = (width - 4) * .5
            d.line([(x1 - ty * r - tx * r * .6, y1 + tx * r - ty * r * .6), (x1 + ty * r + tx * r * .6, y1 - tx * r + ty * r * .6)],
                   fill=ink, width=2)


# Each knot as strokes drawn one over the other, in a box of -1..1 across and -1..1 down.
def _loop(cx, r, turn=1):
    return [(cx - r * 1.1, 0), (cx - r * .2, -r * turn * .2), (cx + r * .5, -r * turn * 1.3), (cx - r * .5, -r * turn * 1.3),
            (cx + r * .2, -r * turn * .2), (cx + r * 1.1, 0)]


def _wraps(n):
    out = []
    for i in range(n):
        x = -.45 + .9 * i / max(1, n - 1)
        out.append([(x - .1, .55), (x + .1, -.55)])
    return out


KNOTS = {
    "record": [[(-1, 0), (-.5, 0)], _loop(0, .5), [(.5, 0), (1, 0)]],                              # overhand
    "overdub": [[(-1, 0), (-.7, 0)], _loop(-.32, .42), _loop(.32, .42), [(.7, 0), (1, 0)]],       # two overhands
    "replace": [[(-1, 0), (-.4, 0), (0, -.65), (.35, -.1), (-.05, .6), (-.35, 0), (0, -.25), (.45, .2), (1, 0)]],   # figure eight
    "insert": [[(-1, 0), (-.3, 0), (-.35, -.8), (.35, -.8), (.3, 0), (1, 0)], [(-.55, -.1), (0, .35), (.55, -.1)]],  # a bight seized
    "multiply": [[(-1, 0), (1, 0)]] + _wraps(5),                                                  # five wraps
    "paste": [[(-1, -.3), (-.2, -.3), (.35, .5), (-.35, .5), (.2, -.3), (1, -.3)], [(-1, .3), (-.3, .3), (0, -.55), (.3, .3), (1, .3)]],
    "undo": [[(-1, .1), (0, .1), (.5, -.6), (.9, 0), (.5, .6), (.1, 0), (.45, -.25)]],            # a slipped loop
    "mute": [[(-1, 0), (-.15, 0)], [(.15, 0), (1, 0)]] + _wraps(3),                                 # bound off
    "restart": [[(-1, .4), (-.45, .4), (0, -.7), (.55, 0), (0, .7), (-.55, 0), (0, -.35), (.45, .4), (1, .4)]],
    "clear": [[(-1, 0), (-.35, 0), (.0, -.55)], [(1, 0), (.35, 0), (0, .55)], [(0, -.55), (.18, -.75)], [(0, .55), (-.18, .75)]],  # untied
}


def knot(d, name, cx, cy, w, h, width, ink, core):
    for stroke in KNOTS[name]:
        rope(d, [(cx + x * w / 2, cy + y * h / 2) for x, y in stroke], width, ink, core)


# ---- the face line: one thin navy rope that ties itself into knots as it crosses the pedal -------------------------
def line_path(d, pts, width, ink, halo, gaps=()):
    """A thin smooth line through the points. halo: a pale edge drawn with each piece, so that where the line crosses
    itself the later piece lies over the earlier one, as a tied rope does."""
    s = _spline(pts, 18)
    step = 6
    for i in range(0, len(s) - 1, step):
        seg = s[i:i + step + 1]
        d.line(seg, fill=halo, width=width + 4, caps=False)
        d.line(s[max(0, i - 2):i + step + 1], fill=ink, width=width)
