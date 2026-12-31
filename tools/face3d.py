"""Knotz's pages as stomp3d scenes, in flat page positions: a wide pale blue-white looper pedal with raised side rails, four
black ribbed knobs at its corners, a blue character window between two blue counters, five small lamps, the spaced name, round
white keys, one thin navy rope tying knots across the face and five metal footswitches; beside it a matching white panel with
the four Q-Link columns. The HEAD and HISTORY pages are the same white enamel. make_skin.py --scene exports them,
tools/stomp3d/bake.py bakes tools/chassis*/. The arrangement follows the kind of pedal it is a study of; the rope, the name
and the lettering are our own drawing.
MIT, (c) 2026 GreasyCratez.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import art      # noqa: E402
import gc_mark  # noqa: E402
import skin     # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
BOLD = os.path.join(HERE, "fonts", "TitilliumWeb-Bold.ttf")

WHITE, NAVY = (208, 221, 229), (16, 28, 88)
TAR = NAVY                                          # the print's ink
RULE = (128, 142, 180)
GLASS = (10, 18, 52)                                # value windows and counters
LCD_BLUE, LCD_CELL = (16, 66, 214), (44, 100, 238)
PILL, PILL_INK = NAVY, (244, 248, 255)
KEY_WHITE, KEY_LIT = (226, 232, 236), (112, 176, 255)
VALUE, DIGIT = (226, 240, 255), (116, 190, 255)
WIN_W, WIN_H = 106, 29
KX, VX = -56, 40

PEDAL = (20, 12, 756, 602)
DECK = (794, 12, 468, 602)
# the pedal
KNOB = 72
KNOB_AT = {"Quantise": (110, 102), "Head Mix": (686, 102), "Dry / Loop": (110, 232), "Decay": (686, 232)}
KNOB_WORDS = {"Quantise": ("QUANTISE", 160), "Head Mix": ("HEAD MIX", 160), "Dry / Loop": ("DRY/LOOP", 285), "Decay": ("DECAY", 285)}
LCD = (260, 84, 276, 96)
LCD_GLASS = (272, 96, 252, 72)
SCREENS = {"Status": (272, 100, 252, 32), "Loop Time": (272, 133, 252, 32)}            # the two lines of the character window
DIGITS = {"Scroll": (163, 88, 88, 52), "Undo Left": (545, 88, 88, 52)}             # the two blue counters (moving pictures)
SCREEN_WORDS = {"Scroll": "BACK", "Undo Left": "UNDOS"}
HSCREENS = {"Loop Time": (84, 40, 108, 50), "Status": (232, 40, 370, 50), "Undo Left": (642, 40, 108, 50)}
LED_Y, LED_WORD_Y = 208, 235
LEDS = (("Multiply", "MULT", 284), ("Insert", "INS", 341), ("Replace", "REPL", 398), ("Overdub", "DUB", 455), ("Record", "REC", 512))
NAME_Y = 286
KEY_D = 52
KEY_X = (118, 198, 608, 688)
KEY_Y = (330, 414)
KEYS = (("Auto", "AUTO", 0, 0), ("Engage", "ENGAGE", 1, 0), ("Stutter Paste", "PASTE", 0, 1), ("Keep", "KEEP", 1, 1),
        ("Mute", "MUTE", 2, 0), ("Clear", "CLEAR", 3, 0), ("Restart", "RESTART", 2, 1), ("Undo", "UNDO", 3, 1))
MID = (("Insert", "INSERT", 282, 404), ("Overdub", "OVERDUB", 506, 404))
MID_WORD_Y = 462
FOOT = (("Multiply", "MULTIPLY", 164), ("Replace", "REPLACE", 398), ("Record", "RECORD", 632))
FOOT_WORD_Y, FOOT_Y, FOOT_D = 516, 566, 60
SEAM_Y = 498
# the panel: four Q-Link columns, top to bottom
COLX = (854, 965, 1076, 1191)
COL_TITLE = ("PLAY", "SPLICE", "CARE", "BLEND")
COL_WS, TITLE_Y, FRAME_Y, FRAME_Y1 = (106, 106, 106, 114), 38, 58, 600
ROWS4 = (122, 256, 390, 524)
DKNOB, DKEY = 54, 52
# HEAD and HISTORY
ROWS = (215, 321, 427, 533)
HEAD_Y = 150
HCOLS = (230, 640, 1050)
YCOLS = (380, 900)


def styles():
    black = dict(shape="barrel", skirt=(10, 11, 13), cap_color=(17, 18, 21), rough=.30, coat=.45, flutes=34, depth=.07)
    return {"deck": dict(black, height=.30), "corner": dict(black, height=.36)}


def _scene(slabs):
    return stomp3d.Scene(slabs=slabs, styles=styles(), camera=dict(zoom=.985, sy=-.008))


def _slab(id, rect, height, radius, **kw):
    return dict(id=id, rect=list(rect), height=height, radius=radius, color=WHITE, finish="satin", finish_opts=dict(spec=.22, coat=.18, rough=.50),
                bevel=.09, collars=(), ink_glow=.06, **kw)


def screens(sc):
    """The character window (two lines) and the two counters."""
    pr = sc.print
    bx, by, bw, bh = LCD
    pr.d.rounded_rectangle([bx, by, bx + bw, by + bh], radius=6, fill=(10, 12, 18, 255))
    x, y, w, h = LCD_GLASS
    pr.d.rounded_rectangle([x, y, x + w, y + h], radius=3, fill=LCD_BLUE + (255,))
    cw = (w - 12) / 16
    for r in range(2):
        for c in range(16):
            pr.d.rectangle([x + 6 + c * cw + 1, y + 5 + r * 33, x + 6 + (c + 1) * cw - 1.5, y + 5 + r * 33 + 29], fill=LCD_CELL + (255,))
    sc.screen(bx + bw / 2, by + bh / 2, bw, bh, (24, 26, 34), bezel=4, height=.050, metal=.3, rough=.35, radius=6)
    for x, y, w, h in DIGITS.values():
        pr.d.rounded_rectangle([x, y, x + w, y + h], radius=8, fill=GLASS + (255,))
        sc.screen(x + w / 2, y + h / 2, w, h, (18, 20, 30), bezel=4, height=.045, metal=.3, rough=.3, radius=8)


def _hardware(sc, widgets):
    for w in widgets:
        if w.get("id", "").startswith("lamp "):
            w["flat"] = True
    for w in widgets:
        if w.get("id", "").startswith("stomp "):                             # five round metal push switches, domed caps
            w["hw"] = dict(dome=True)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=(120, 132, 158), key=KEY_WHITE)


def _rope(pr, pts, width=4):
    art.line_path(pr.d, pts, width, NAVY + (255,), WHITE + (255,))


# the face line: in from the left under the keys, up round INSERT, tied in an overhand knot between the two middle
# switches, round OVERDUB, back through the middle and out under the right keys. It keeps clear of every word.
def _knot(cx, cy, s):
    """An overhand knot (an opened trefoil), left end first."""
    import math
    pts = []
    for i in range(0, 25):
        t = math.pi + .42 + (2 * math.pi - .84) * i / 24
        pts.append((cx + s * (math.sin(t) + 2 * math.sin(2 * t)), cy - s * (math.cos(t) - 2 * math.cos(2 * t))))
    return pts[::-1]


def _ring(cx, cy, rx, ry, a0, a1, n=14):
    """Part of an oval, angles in degrees clockwise from 3 o'clock."""
    import math
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


FACE_LINE = ([(26, 481), (90, 473), (160, 479), (216, 473), (233, 455), (256, 426)]
             + _knot(336, 372, 19)[2:-2]                                     # tied: an overhand knot between the two switches
             + [(408, 424), (440, 420), (464, 394), (472, 358), (452, 332), (422, 330), (402, 352), (404, 392), (430, 416), (470, 416),
                (520, 388), (548, 352), (532, 324), (498, 320), (478, 342), (486, 368), (522, 378), (560, 386), (568, 418),
                (540, 436), (500, 426), (466, 428), (446, 452), (456, 482), (516, 489), (600, 484), (690, 472), (770, 480)])


def _rail(sc, x0, x1, y0, y1, lean=0.0):
    """A raised side rail with round ends."""
    import math
    r = (x1 - x0) / 2
    cx = x0 + r
    ring = [(cx + r * math.cos(math.radians(a)), y0 + r - r * math.sin(math.radians(a))) for a in range(0, 181, 12)]
    ring += [(cx - r * math.cos(math.radians(a)), y1 - r + r * math.sin(math.radians(a))) for a in range(0, 181, 12)]
    ring = [(px + lean * (py - y0) / (y1 - y0), py) for px, py in ring]
    sc.plate("pedal", [[ring]], .12, WHITE, bevel=.045, rough=.42, coat=.25, spec=.3)


def build(widgets):
    sc = _scene([_slab("pedal", PEDAL, .80, 46, flare=.034), _slab("deck", DECK, .42, 26)])
    pr = sc.print
    x, y, w, h = PEDAL
    _rail(sc, x + 7, x + 39, y + 14, y + h - 14, -11)
    _rail(sc, x + w - 39, x + w - 7, y + 14, y + h - 14, 11)
    for tx in (236, 328, 468, 562):                              # the jacks at the back edge
        sc.plate("pedal", [[[(tx - 14, y - 6), (tx + 14, y - 6), (tx + 14, y + 8), (tx - 14, y + 8)]]], .02, (170, 174, 180), base=-.14, metal=.9, rough=.3, bevel=.008)
    for t, tx in (("IN L", 236), ("IN R", 328), ("OUT L", 468), ("OUT R", 562)):
        pr.text((tx, 48), t, BOLD, 19, NAVY, track=.6)
    screens(sc)
    for name, word in SCREEN_WORDS.items():
        sx, sy, sw, sh = DIGITS[name]
        pr.text((sx + sw / 2, sy + sh + 21), word, BOLD, 19, NAVY, track=.8)
    pr.mark(gc_mark, 207, 208, 72, NAVY)
    pr.d.line([(58, SEAM_Y), (738, SEAM_Y)], fill=(140, 156, 170, 255), width=2.2)          # where the front lip steps down
    pr.d.line([(58, SEAM_Y + 2), (738, SEAM_Y + 2)], fill=(244, 249, 252, 255), width=1.6)
    pr.text((589, 198), "LOOPS NOT", BOLD, 18, NAVY, track=.3)
    pr.text((589, 220), "SAVED", BOLD, 18, NAVY, track=.3)
    for _, word, lx in LEDS:
        pr.text((lx, LED_WORD_Y), word, SEMI, 21, NAVY, track=.6)
    pr.text((398, NAME_Y), "KNOTZ", SEMI, 60, NAVY, track=29.0, bold=.55, wide=True)
    for name, (word, wy) in KNOB_WORDS.items():
        pr.text((KNOB_AT[name][0], wy), word, SEMI, 21, NAVY, track=.4)
    for _, word, c, r in KEYS:
        pr.text((KEY_X[c], KEY_Y[r] + 41), word, SEMI, 20, NAVY, track=.3)
    for _, word, mx, _y in MID:
        pr.text((mx, MID_WORD_Y), word, SEMI, 21, NAVY, track=.8)
    for _, word, fx in FOOT:
        pr.text((fx, FOOT_WORD_Y), word, SEMI, 21, NAVY, track=1.0)
    _rope(pr, FACE_LINE, 3.0)
    for cx, cw, title in zip(COLX, COL_WS, COL_TITLE):
        pr.text((cx, TITLE_Y), title, BOLD, 21, NAVY, track=1.6)
        pr.d.rounded_rectangle([cx - cw / 2, FRAME_Y, cx + cw / 2, FRAME_Y1], radius=14, outline=RULE + (255,), width=1.5)
    for c in widgets:
        if c.get("label"):
            pr.text(c["label_at"], c["label"], SEMI, 22 if c.get("kind") == "knob" else 23, NAVY, track=.2, bold=.15)
    _hardware(sc, widgets)
    return sc


def _page(widgets, heads, cols, width):
    sc = _scene([_slab("page", (24, 14, 1232, 600), .42, 30)])
    pr = sc.print
    for x, t in zip(cols, heads):
        pr.text((x, HEAD_Y), t, BOLD, 23, NAVY, track=2.6)
        pr.d.rounded_rectangle([x - width / 2, HEAD_Y - 23, x + width / 2, 592], radius=16, outline=RULE + (255,), width=1.5)
    for c in widgets:
        if c.get("label"):
            pr.text(c["label_at"], c["label"], BOLD, 19, NAVY, track=.8)
    return sc


def build_head(widgets):
    sc = _page(widgets, ("SECOND HEAD", "HOW IT MOVES", "THE LOOP"), HCOLS, 340)
    pr = sc.print
    pr.text((176, 70), "KNOTZ", BOLD, 44, NAVY, track=11.0, wide=True, bold=.5)
    pr.text((566, 44), "HEAD A, B AND C EACH KEEP THEIR OWN", SEMI, 21, NAVY, track=.8, bold=.2)
    pr.text((566, 72), "PITCH, REVERSE, STUTTER, DRIFT AND FEED", SEMI, 21, NAVY, track=.8, bold=.2)
    _rope(pr, [(780, 72), (850, 62), (916, 92), (946, 58), (914, 40), (892, 70), (940, 94), (986, 72), (1014, 40), (1040, 66), (1010, 86), (1000, 58),
               (1036, 44), (1060, 66), (1076, 74)], 3.5)
    pr.mark(gc_mark, 1160, 66, 80, NAVY)
    _hardware(sc, widgets)
    return sc


def build_history(widgets):
    sc = _page(widgets, ("SCROLL BACK", "IN TIME"), YCOLS, 400)
    pr = sc.print
    for name, word in (("Loop Time", "LENGTH"), ("Status", "WHAT THE LOOP IS DOING"), ("Undo Left", "UNDO STEPS")):
        x, y, w, h = HSCREENS[name]
        pr.d.rounded_rectangle([x, y, x + w, y + h], radius=8, fill=(LCD_BLUE if name == "Status" else GLASS) + (255,))
        sc.screen(x + w / 2, y + h / 2, w, h, (18, 20, 30), bezel=4, height=.045, metal=.3, rough=.3, radius=8)
        pr.text((x + w / 2, y + h + 20), word, BOLD, 18, NAVY, track=.6)
    _rope(pr, [(790, 76), (860, 66), (926, 96), (956, 62), (924, 44), (902, 74), (950, 98), (996, 76), (1024, 44), (1050, 70), (1020, 90), (1010, 62),
               (1046, 48), (1080, 74)], 3.5)
    pr.mark(gc_mark, 1156, 66, 80, NAVY)
    for i, t in enumerate(("SCROLL STEPS", "BACK THROUGH", "WHAT WAS", "WRITTEN.", "", "KEEP ADOPTS IT.")):
        if t:
            pr.text((1175, 250 + 30 * i), t, SEMI, 19, NAVY, track=.3, bold=.2)
    _hardware(sc, widgets)
    return sc
