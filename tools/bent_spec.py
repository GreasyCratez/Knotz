"""bent_spec.py - Knotz's BENT page: what goes on its board (drawn by tools/bent_board.py, the family's shared board;
this file only says what is on this plugin's board).

The board is the looper's workings: the write counter, the long memory, the list of pieces. The bends:
  SHUFFLE  the pieces come out of order     SLIP    the rope slips, the head falls behind
  STUCK    the second head sticks           GAPS    a hole at every knot
  LIES     Undo goes back too far           FRAY    bits fray off the loop
  DRAG     the loop is read in steps        BEND    the toggle that switches all of it in
Sailcloth cream solder mask ("sailcloth"), tar-black print, a seahorse in the copper, REV GC-201.
(The brief named an octopus; QuadBank already has one, so a seahorse.)

Q-Links in COLUMNS; bent_board.py stays byte-identical to the family's master (layout registered at run time).
MIT, (c) 2026 GreasyCratez.
"""
import art
from PIL import Image, ImageDraw

import bent_board as bb

bb.MASKS["sailcloth"] = dict(sub=(196, 184, 154), pour=(222, 212, 184), hi=(214, 204, 174), hi2=(190, 176, 144), hatch=(188, 174, 140),
                             panel=(34, 29, 24), line=(238, 230, 208), dim=(224, 214, 190), edge=(120, 106, 80), bevel=(250, 244, 228))

_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    if kind != "seahorse":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    oval = lambda cx, cy, rx, ry, fill=255: d.ellipse([at(cx - rx, cy - ry), at(cx + rx, cy + ry)], fill=fill)  # noqa: E731
    line = lambda pts, wd, fill=255: d.line([at(*p) for p in pts], fill=fill, width=int(bb.P(wd * s)), joint="curve")  # noqa: E731
    oval(72, 34, 24, 22)                                                          # head
    d.polygon([at(*p) for p in ((56, 28), (14, 44), (16, 56), (60, 48))], fill=255)   # the long snout
    for k, (cx, cy) in enumerate(((88, 12), (98, 24), (102, 38))):               # crown
        d.polygon([at(*p) for p in ((78, 26), (cx, cy - 4), (92, 40))], fill=255)
    body = [(80, 46, 17), (86, 62, 22), (90, 80, 27), (88, 100, 25), (80, 116, 18), (72, 128, 13), (70, 140, 10)]
    for cx, cy, r in body:
        oval(cx, cy, r, r)
    import math
    for i in range(70):                                                           # the tail, coiled like a rope end
        a = math.radians(180 - i * 7.0)
        r = 24 - i * .26
        cx, cy = 92 + r * math.cos(a), 142 + r * math.sin(a) * .9
        oval(cx, cy, max(2.5, 9 - i * .09), max(2.5, 9 - i * .09))
    d.polygon([at(*p) for p in ((112, 66), (136, 78), (132, 100), (112, 98))], fill=255)   # back fin
    for t in range(4):
        line([(114, 72 + 8 * t), (132, 80 + 6 * t)], 1.6, 0)
    oval(70, 30, 6, 6, 0)                                                         # eye
    oval(70, 30, 2.5, 2.5)
    for k in range(5):                                                            # belly rings
        line([(62 + k * 2, 62 + 13 * k), (84, 68 + 12 * k)], 2.2, 0)
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout -----------------------------------------------------------------------------------------
COL_X = (40, 962)
ROW_Y = (44, 186, 328, 470)


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -----------------------------------------------------------------------------------------------------
def parts(d, lyr):
    _ = lyr
    ink = (30, 26, 22, 255)
    d.rounded_rectangle([bb.P(486), bb.P(556), bb.P(954), bb.P(611)], radius=bb.P(10), fill=(34, 29, 24, 255))
    for i, t in enumerate(("0-20 s", "20-40", "40-60", "60-80")):                  # the long memory
        bb.dip(d, 500 + 92 * i, 116, 8, 66, 40, ("RAM", t), socket=False, print_size=13)
    for xy, t in (((640, 162), "ONE LONG ROPE, TIED IN PIECES"), ((452, 74), "dealt out"), ((440, 510), "frayed!"), ((800, 512), "drags"), ((862, 290), "lies")):
        bb.silk_text(d, xy, t, 17, fill=ink, bold=True, anchor="mm")
    for i, k in enumerate(("record", "paste", "multiply", "clear")):                # knots in silkscreen
        art.knot(d, k, bb.P(470 + 112 * i), bb.P(218), bb.P(84), bb.P(34), bb.P(10), ink, (246, 240, 222, 255))
    bb.dip(d, 494, 470, 8, 80, 34, ("PIECES",), socket=False, print_size=13)
    bb.dip(d, 800, 470, 8, 80, 34, ("UNDO",), socket=False, print_size=13)
    bb.trimpot(d, 806, 260, 28, 65)
    bb.ceramic(d, 472, 300, 13, "1n")
    bb.glass_diode(d, 470, 380, (200, 90, 60), (30, 30, 30))
    bb.film_box(d, 788, 350, 50, 26, "CLK")


SPEC = dict(
    mask="sailcloth",
    title="KNOTZ",
    rev="REV GC-201",
    mascot=("seahorse", 570, 252, 1.0),
    seed=201,
    top=[
        dict(kind="knob", param="Shuffle", name="Shuffle", pad_dx=LPAD, to=(470, 116), path=[lpad(0), (384, lpad(0)[1]), (384, 132), (400, 116), (470, 116)]),
        dict(kind="knob", param="Slip", name="Slip", pad_dx=LPAD, to=(452, 470), path=[lpad(1), (366, lpad(1)[1]), (366, 450), (386, 470), (452, 470)]),
        dict(kind="knob", param="Stuck", name="Stuck", pad_dx=LPAD, to=(459, 300), path=[lpad(2), (366, lpad(2)[1]), (402, 300), (459, 300)]),
        dict(kind="knob", param="Gaps", name="Gaps", pad_dx=LPAD, to=(452, 380), path=[lpad(3), (366, lpad(3)[1]), (400, 380), (452, 380)]),
    ],
    bottom=[
        dict(kind="knob", param="Lies", name="Lies", pad_dx=RPAD, to=(806, 246), path=[rpad(0), (906, rpad(0)[1]), (906, 230), (890, 246), (806, 246)]),
        dict(kind="knob", param="Fray", name="Fray", pad_dx=RPAD, to=(813, 350), path=[rpad(1), (920, rpad(1)[1]), (920, 334), (904, 350), (813, 350)]),
        dict(kind="knob", param="Drag", name="Drag", pad_dx=RPAD, to=(838, 470), path=[rpad(2), (936, rpad(2)[1]), (936, 454), (920, 470), (838, 470)]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(532, 116), (560, 116)], [(624, 116), (652, 116)], [(716, 116), (744, 116)],
        [(534, 470), (760, 470)],
        [(486, 300), (540, 300), (560, 320)],
        [(792, 260), (760, 260), (730, 290)],
        [(762, 350), (720, 350)],
    ],
    vias=[(560, 320), (730, 290)],
    parts=parts,
    tape=[],
    wires=[((494, 500), (620, 540), (720, 420), (788, 366), (40, 140, 110))],
    leads=[],
    glue=[],
    kapton=[],
    sticker=(706, 50, 5),
    notes=[],
    arrows=[],
    skulls=[(650, 514, 11)],
    stars=[(560, 52), (930, 560)],
    tag=(744, 512),
    legend=(574, 566),
)

PRODUCT = "Knotz"
TABS = ["PEDAL", "HEAD", "HISTORY", "BENT"]
ACTIVE = 3
DEMO = {"Shuffle": (0.35, "35 %"), "Slip": (0.5, "50 %"), "Stuck": (0.15, "15 %"), "Gaps": (0.0, "0 %"),
        "Lies": (0.6, "60 %"), "Fray": (0.45, "45 %"), "Drag": (0.2, "20 %"), "Bend": (1, "")}
