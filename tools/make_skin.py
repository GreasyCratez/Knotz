#!/usr/bin/env python3
"""Knotz skin: writes the Plugin Skins folder (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL     the white looper pedal (corner knobs, windows, lamps, round keys, footswitches) and a panel of four
            Q-Link columns beside it.
  HEAD      the second head, how it moves, and the loop's own cuts.
  HISTORY   Scroll, Scroll Step, Keep, Undo; Quantise, Restart, Mute, Clear.
  BENT      the circuit-bent board (tools/bent_board.py + tools/bent_spec.py), two Q-Link columns.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir> [--page head|history]]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, button_data, knob_overlay_data, menu_overlay_data, overlay_component)  # noqa: E402
import bent_board  # noqa: E402
import bent_spec   # noqa: E402
import face3d as F  # noqa: E402
import params as T  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402
VALUE_COL = F.VALUE

CH = None
SS = 4
P = {n: i for i, n in enumerate(T.NAMES)}
DEMO, DEMO_TEXT = dict(T.DEFAULTS), dict(T.TEXTS)
R = "%d %d %d %d"
BGC = "ff5e4330"                                       # the desk's brown, so a late picture never flashes grey


def H(name):
    return "Parameter %d" % P[name]


def pill(pill_w, text, size=19, pill_h=34, track=.4):
    def draw(w, on):
        ink = F.PILL_INK if on else F.TAR
        im = Image.new("RGBA", (w["w"] * SS, w["h"] * SS), (F.PILL if on else ink) + (0,))
        d = ImageDraw.Draw(im)
        cx, cy = im.width / 2, im.height / 2
        if on:
            d.rounded_rectangle([cx - pill_w * SS / 2, cy - pill_h * SS / 2, cx + pill_w * SS / 2, cy + pill_h * SS / 2], radius=7 * SS, fill=F.PILL + (255,))
        f = ImageFont.truetype(F.SEMI, int(size * SS))
        x = cx - stomp3d.text_width(F.SEMI, int(size * SS), text, track * SS) / 2
        for c in text:
            d.text((x, cy + size * SS * .35), c, font=f, fill=ink + (255,), anchor="ls")
            x += f.getlength(c) + track * SS
        return im.resize((w["w"], w["h"]), Image.LANCZOS)
    return draw


# ---- widgets ------------------------------------------------------------------------------------------------------
def knob(wg, p, x, y):
    wg.append(dict(kind="knob", param=p, cx=x + F.KX, cy=y, wx=x + F.VX, wy=y + 14, size=F.DKNOB, style="deck", ww=F.WIN_W, wh=F.WIN_H,
                   label=p.upper(), label_at=(x + F.VX, y - 20), frames=FRAMES))
    if p in T.CHOICES:
        wg[-1]["overlay"] = "menu overlay"


def words(wg, p, x, y, names, widths, label=None, gap=6):
    left = x - sum(widths) / 2
    for i, t in enumerate(names):
        wg.append(dict(kind="legend", param=p, idx=i, n=len(names), x=left + sum(widths[:i]), y=y - 12, w=widths[i], h=50, text=t, size=19, track=.4,
                       draw_img=pill(widths[i] - gap, t), img="%s_%d" % (p.lower().replace(" ", "_"), i)))
    wg[-1].update(label=(label or p).upper(), label_at=(x, y - 28))


def key(wg, p, cx, cy, momentary=False, w=None, h=None):
    s = p.lower().replace(" ", "_")
    wg.append(dict(kind="button", param=p, cx=cx, cy=cy, w=w, h=h, sizes=[24], text=KEY_TEXT.get(p, p.upper()), text_on=None, color=F.KEY_WHITE,
                   lit=F.KEY_LIT, ink=F.NAVY, ink_on=(255, 255, 255), off="key_%s_off.png" % s, on="key_%s_on.png" % s, pad=10, pad_y=10,
                   pure=1.2, glow=.75, momentary=momentary))


def cap(wg, p, cx, cy, d):
    """A round white key, its word printed under it."""
    s = p.lower().replace(" ", "_")
    side = "face" if cx < F.DECK[0] else "deck"                 # the two keys of one parameter keep their own pictures
    wg.append(dict(kind="button", id="%s %s" % (side, p), param=p, cx=cx, cy=cy, size=d,
                   draw=lambda dr, x, y, k, on: None, color=F.KEY_WHITE, lit=F.KEY_LIT, off="%s_%s_off.png" % (side, s), on="%s_%s_on.png" % (side, s),
                   pad=8, pad_y=8, pure=1.2, glow=.75, momentary=p in MOMENTARY))


COUNTS = []
MOMENTARY = ("Undo", "Restart", "Clear", "Keep")
KEY_TEXT = {"Stutter Paste": "PASTE"}
FRAMES = 64


def ids(wg, pre):
    for w in wg:
        w.setdefault("id", "%s %s %s" % (pre, w["param"], w.get("idx", "")))
    return wg


def face_widgets():
    wg = []
    for p, (x, y) in F.KNOB_AT.items():                       # the four corner knobs
        wg.append(dict(kind="knob", id="face " + p, param=p, cx=x, cy=y, wy=None, size=F.KNOB, style="corner", frames=FRAMES))
        if p in T.CHOICES:
            wg[-1]["overlay"] = "menu overlay"
    for p, _, x in F.LEDS:
        wg.append(dict(kind="led", param=p, id="lamp " + p, cx=x, cy=F.LED_Y, r=8, strip="led_%s.png" % p.lower(), frames=2, glow_box=42,
                       colors=[(90, 255, 40)], off=(30, 46, 30)))
    for p, _, c, r in F.KEYS:
        cap(wg, p, F.KEY_X[c], F.KEY_Y[r], F.KEY_D)
    for p, _, x, y in F.MID:
        wg.append(dict(kind="stomp", id="stomp " + p, param=p, cx=x, cy=y, size=F.FOOT_D))
    for p, _, x in F.FOOT:
        wg.append(dict(kind="stomp", id="stomp " + p, param=p, cx=x, cy=F.FOOT_Y, size=F.FOOT_D))
    for x, col in zip(F.COLX, T.PEDAL):                       # the panel: the Q-Link columns
        for y, p in zip(F.ROWS4, col):
            word = KEY_TEXT.get(p, p.upper())
            if p in F.KNOB_AT:
                wg.append(dict(kind="knob", id="deck " + p, param=p, cx=x, cy=y, wx=x, wy=y + 48, size=F.DKNOB, style="deck", ww=98, wh=28,
                               label=word.replace(" / ", "/"), label_at=(x, y - 48), frames=FRAMES))
                if p in T.CHOICES:
                    wg[-1]["overlay"] = "menu overlay"
            else:
                cap(wg, p, x, y, F.DKEY)
                wg[-1].update(label=word, label_at=(x, y + 46), label_size=20)
    return wg


def head_widgets():
    wg = []
    for c, col in enumerate(T.HEAD):
        x = F.HCOLS[c]
        for r, p in enumerate(col):
            y = F.ROWS[r]
            if p == "Reverse":
                words(wg, p, x, y, ("FORWARD", "REVERSE"), (118, 118))
            elif p == "Head":
                words(wg, p, x, y, ("A", "B", "C"), (72, 72, 72))
            else:
                knob(wg, p, x, y)
    return ids(wg, "head")


def history_widgets():
    wg = []
    for c, col in enumerate(T.HISTORY):
        x = F.YCOLS[c]
        for r, p in enumerate(col):
            y = F.ROWS[r]
            if p == "Quantise":
                words(wg, p, x, y, ("OFF", "STEP", "BAR"), (84, 84, 84))
            elif p in ("Scroll", "Scroll Step"):
                knob(wg, p, x, y)
            else:
                key(wg, p, x, y, momentary=p in MOMENTARY, w=190, h=56)
    return ids(wg, "history")


def screen_entries(chassis, history=False):
    out = []
    for name, (x, y, w, h) in (F.HSCREENS if history else F.SCREENS).items():
        a, b = chassis.at(x, y), chassis.at(x + w, y + h)
        box = (int(round(a[0])) + 4, int(round(a[1])) + 3, int(round(b[0] - a[0])) - 8, int(round(b[1] - a[1])) - 6)
        out.append((name, box))
    return out


def _seven(n, w, h):
    """Two blue seven-segment digits, the unlit segments faint."""
    S = 4
    im = Image.new("RGBA", (w * S, h * S), F.DIGIT + (0,))
    d = ImageDraw.Draw(im)
    on_of = ("abcdef", "bc", "abged", "abgcd", "fgbc", "afgcd", "afgedc", "abc", "abcdefg", "abcdfg")
    dw, dh, t = 24, 38, 5.6
    for k, ch in enumerate("%2d" % n):
        x0, y0 = w / 2 - dw - 4 + k * (dw + 8), (h - dh) / 2
        seg = {"a": (x0 + 3, y0, x0 + dw - 3, y0 + t), "g": (x0 + 3, y0 + dh / 2 - t / 2, x0 + dw - 3, y0 + dh / 2 + t / 2),
               "d": (x0 + 3, y0 + dh - t, x0 + dw - 3, y0 + dh), "f": (x0, y0 + 3, x0 + t, y0 + dh / 2 - 1),
               "b": (x0 + dw - t, y0 + 3, x0 + dw, y0 + dh / 2 - 1), "e": (x0, y0 + dh / 2 + 1, x0 + t, y0 + dh - 3),
               "c": (x0 + dw - t, y0 + dh / 2 + 1, x0 + dw, y0 + dh - 3)}
        for name, box in seg.items():
            lit = ch != " " and name in on_of[int(ch)]
            slant = lambda x, y: ((x + (y0 + dh / 2 - y) * .10) * S, y * S)  # noqa: E731
            a, b, c, e = box
            d.polygon([slant(a, b), slant(c, b), slant(c, e), slant(a, e)], fill=F.DIGIT + (255 if lit else 40,))
    return im.resize((w, h), Image.LANCZOS)


def counters(chassis):
    out = []
    for name, (x, y, w, h) in F.DIGITS.items():
        a, b = chassis.at(x, y), chassis.at(x + w, y + h)
        box = [int(round(a[0])) + 3, int(round(a[1])) + 2, int(round(b[0] - a[0])) - 6, int(round(b[1] - a[1])) - 4]
        n = len(T.CHOICES[name]) if name in T.CHOICES else 66                  # Undo Left is 0..65
        strip = Image.new("RGBA", (box[2], box[3] * n), (0, 0, 0, 0))
        for i in range(n):
            strip.paste(_seven(i, box[2], box[3]), (0, i * box[3]))
        out.append(dict(name="count " + name, param=name, box=box, frames=n, film=strip, strip="count_%s.png" % name.split()[0].lower()))
    return out


def page_children(face, chassis=None, screens=False, history=False, extra=()):
    children = []
    for w in extra:
        img = obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", w["strip"]), ("numFrames", w["frames"]), ("handleName", "Data"))
        children.append(entry(w["name"], "Image", img, R % tuple(w["box"]), "No", "Hide", "Always", remap=[("Data", H(w["param"]))]))
    if screens:
        for name, box in screen_entries(chassis, history):
            colour = VALUE_COL
            children.append(entry("words " + name, "Label", skin._label(colour, 32.0), R % box, "No", "Show", "Always",
                                  remap=[("Data", H(name))]))
    order = {"led": 0, "knob": 1, "legend": 2, "button": 3, "stomp": 4}
    for w in sorted(face, key=lambda w_: order[w_["kind"]]):
        remap = [("Data", H(w["param"]))]
        if w["kind"] == "legend":
            children.append(entry("%s %d" % (w["id"], w["idx"]), "Button", button_data(w["img"] + "_on.png", w["img"] + "_off.png", w["idx"], w["n"]),
                                  R % (w["x"], w["y"], w["w"], w["h"]), "No", "Hide", "Always", remap=remap))
        else:
            children.append(skin.entry_for(w, H, remap))
    return children


def rects_of(face, columns, chassis):
    parts = [w for w in face if w.get("label") or w["kind"] == "legend" or (w["kind"] in ("button", "knob") and w["id"].startswith(("head", "history")))]
    return [skin.qrect(parts, c, ch=chassis, side=7) for c in columns]


NAME_ROOM, HEAD_ROOM = 24, 22


def widen(face, chassis):
    """The panel's controls take in their own printed names (a key's below it, a knob's above), and share one width, so
    a tap on a name works too and each Q-Link frame sits evenly round its column."""
    mid, wide = {}, {}
    for cx, col in zip(F.COLX, T.PEDAL):                       # each column is centred on, and as wide as, its printed names
        at = chassis.at(cx, 310)[0]
        names = [t for t in chassis.a["texts"] if abs((t[0] + t[2]) / 2 - at) < 30 and t[1] > 66]
        lo, hi = min(t[0] for t in names), max(t[2] for t in names)
        mid.update({p: (lo + hi) / 2 for p in col})
        wide.update({p: max(90, int(round(hi - lo)) + 14) - 8 for p in col})
    for w in face:
        if not w["id"].startswith("deck "):
            continue
        x, y, cw, h = w.get("box") or w["cell"]
        pw = wide[w["param"]]
        nx = int(round(mid[w["param"]] - pw / 2))
        if w["kind"] == "button":
            w["grow"] = (x - nx, 0, pw, h + NAME_ROOM)
            w["box"] = [nx, y, pw, h + NAME_ROOM]
        else:
            dx, dy = x - nx, HEAD_ROOM
            w["cell"] = [nx, y - dy, pw, h + dy]
            w["knob"] = [w["knob"][0] + dx, w["knob"][1] + dy] + list(w["knob"][2:])
            w["value"] = [w["value"][0] + dx, w["value"][1] + dy] + list(w["value"][2:])


def grow_images(face, assets, save):
    done = set()
    for w in face:
        if "grow" in w:
            ox, oy, gw, gh = w["grow"]
            for name in (w["off"],) if w.get("momentary") else (w["off"], w["on"]):
                if name in done:
                    continue
                done.add(name)
                im = Image.new("RGBA", (gw, gh), (0, 0, 0, 0))
                im.paste(assets[name], (ox, oy))
                save(name, im)


def deck_rects(face):
    """The panel's live Q-Link frames: each column's controls with the same gap on every side."""
    by = {w["param"]: w.get("box") or w["cell"] for w in face if w["id"].startswith("deck ")}
    out = []
    for col in T.PEDAL:
        b = [by[p] for p in col]
        x0, y0 = min(v[0] for v in b) - 4, min(v[1] for v in b) - 4
        x1, y1 = max(v[0] + v[2] for v in b) + 4, max(v[1] + v[3] for v in b) + 4
        out.append("%d %d %d %d" % (x0, y0, x1 - x0, y1 - y0))
    return out


def build_tui(face, head, hist, chf, chh, chy, cells):
    defs = list(cells.items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))
    defs.append(("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), BGC)))

    def tab(name, i, kids, bg, q):
        return obj(("version", 1), ("tabName", name), ("fnKeyIndex", i), ("fnKeySubIndex", 0),
                   ("componentDefinition", component_definition([], kids, BGC, bg_image=bg)), ("qlinkBoundsData", q))
    r1, r2, r3 = deck_rects(face), rects_of(head, T.HEAD, chh), rects_of(hist, T.HISTORY, chy)
    tabs = [tab("PEDAL", 0, page_children(face, chf, True, extra=COUNTS), "bg_pedal.png", r1),
            tab("HEAD", 1, page_children(head), "bg_head.png", r2),
            tab("HISTORY", 2, page_children(hist, chy, True, True), "bg_history.png", r3)]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(tab("BENT", 3, bchildren, "bg_bent.png", brects))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in T.CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in T.BOOLS]
    names = [k for k, _ in defs]
    if len(set(names)) != len(names):
        sys.exit("make_skin: a definition name is used twice")
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))
    return obj(("pageData", page)), (r1, r2, r3)


def build_qlinks():
    def qmap(cols):
        m = {}
        for c, params in enumerate(cols):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    pages = [(1, 1, T.PEDAL), (2, 1, T.HEAD), (3, 1, T.HISTORY), (4, 1, bent_spec.qlink_columns(bent_spec.SPEC))]
    entries = [obj(("Tab", t), ("SubTab", s), ("Bank Direction", "Column"), ("Q-Links", qmap(c))) for t, s, c in pages]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(T.PEDAL)))


def render_preview(bg, face, assets, chassis=None, screens=False, rects=(), demo=None, texts=None, history=False):
    norm = lambda p: float((demo or {}).get(p, DEMO.get(p, 0)))  # noqa: E731
    text = {**DEMO_TEXT, **(texts or {})}
    im = bg.convert("RGBA")
    if screens:
        d = ImageDraw.Draw(im)
        for name, (x, y, w, h) in screen_entries(chassis, history):
            d.text((x + w / 2, y + h / 2), str(text.get(name, "")), font=ImageFont.truetype(F.SEMI, 28), fill=VALUE_COL, anchor="mm")
    for w in (COUNTS if screens and not history else ()):
        i = int(round(norm(w["param"]) * (w["frames"] - 1)))
        im.alpha_composite(stomp3d.frame(assets[w["strip"]], i, w["frames"]), tuple(w["box"][:2]))
    for w in face:
        if w["kind"] == "legend":
            on = int(round(norm(w["param"]) * (w["n"] - 1))) == w["idx"]
            im.alpha_composite(assets[w["img"] + ("_on.png" if on else "_off.png")], (w["x"], w["y"]))
        else:
            skin.preview(im, w, assets, norm, text.get(w["param"], ""), ImageFont.truetype(F.SEMI, 21), VALUE_COL)
    for q in rects:
        x, y, w_, h = map(int, q.split())
        ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(255, 138, 0, 255), width=3)
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene")
    ap.add_argument("--page")
    a = ap.parse_args()
    if a.scene:
        widgets, build = {"head": (head_widgets, F.build_head), "history": (history_widgets, F.build_history)}.get(a.page, (face_widgets, F.build))
        build([{k: v for k, v in w.items() if k != "draw_img"} for w in widgets()]).export(a.scene)
        return
    chf = stomp3d.Chassis(os.path.join(HERE, "chassis"))
    chh = stomp3d.Chassis(os.path.join(HERE, "chassis_head"))
    chy = stomp3d.Chassis(os.path.join(HERE, "chassis_history"))
    face = skin.place(chf, face_widgets())
    widen(face, chf)
    head = skin.place(chh, head_widgets())
    hist = skin.place(chy, history_widgets())
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    pointers = {"deck": dict(color=(255, 255, 255), edge=(0, 0, 0, 90), bar=True, width=4.6, r0=.10, r1=.76, frames=FRAMES),
                "corner": dict(color=(255, 255, 255), edge=(0, 0, 0, 90), bar=True, width=5.6, r0=.10, r1=.76, frames=FRAMES)}
    for pre, wg, ch in (("", face, chf), ("h_", head, chh), ("y_", hist, chy)):
        for w in wg:                                        # each page's parts get their own names
            if pre and w["kind"] == "knob":
                w["strip"] = pre + w["strip"]
            if pre and w["kind"] == "button":
                w["on"], w["off"] = pre + w["on"], pre + w["off"]
        skin.save_parts(ch, wg, save, pointers, F.SEMI)
    grow_images(face, assets, save)
    bgs = {"pedal": chf.background(), "head": chh.background(), "history": chy.background()}
    for n, im in bgs.items():
        im.convert("RGB").save(os.path.join(a.out, "bg_%s.png" % n), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    COUNTS[:] = counters(chf)
    for w in COUNTS:
        save(w["strip"], w["film"])

    cells = {}
    for wg in (face, head, hist):
        cells.update(skin.defs(wg, VALUE_COL, height=25.0))
    tui, (r1, r2, r3) = build_tui(face, head, hist, chf, chh, chy, cells)
    for name, data in (("TUI.json", tui), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        if os.path.isdir(a.preview):
            shutil.rmtree(a.preview)
        os.makedirs(a.preview)
        bent = bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO)
        busy = {"Overdub": 1, "Head": .5, "Quantise": 1, "Reverse": 1}
        words_ = {"Status": "OVERDUBBING", "Loop Time": "6.0 s", "Undo Left": "3", "Quantise": "Bar"}
        shots = [("PEDAL (clean)", render_preview(bgs["pedal"], face, assets, chf, True)),
                 ("PEDAL (Q-Links)", render_preview(bgs["pedal"], face, assets, chf, True, r1, busy, words_)),
                 ("HEAD", render_preview(bgs["head"], head, assets)), ("HEAD (Q-Links)", render_preview(bgs["head"], head, assets, rects=r2, demo=busy)),
                 ("HISTORY", render_preview(bgs["history"], hist, assets, chy, True, history=True)),
                 ("HISTORY (Q-Links)", render_preview(bgs["history"], hist, assets, chy, True, r3, busy, words_, True)), ("BENT", bent)]
        for name, im in shots:
            im.convert("RGB").save(os.path.join(a.preview, "Knotz - %s.png" % name))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
