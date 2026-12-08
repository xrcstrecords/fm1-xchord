"""FM1-xchord manual page: one annotated FM-1 panel (every control's job), the screen, and the three modes on the keys.
Panel geometry after AMBx's manual panel (from AMBx's web emulator).
    python3 -I docs/build.py      (needs Pillow; writes docs/index.html)
Example key: D natural minor."""
import base64
from pathlib import Path

HERE = Path(__file__).resolve().parent
BODY, TRAY, KNOB, BTNC, LABEL, DIM = "#34363b", "#232529", "#1c1e21", "#2c2f33", "#ecebe6", "#a9abb0"
CHORD, MOD, OCT, CLR, SET, OFF = "#f2b552", "#7fc4e8", "#b6a2f0", "#ef7d6b", "#9fd37f", "#5d6066"
F = "font-family=\"'Barlow Semi Condensed','Arial Narrow',Arial,sans-serif\""
MONO = "font-family=\"'JetBrains Mono',Menlo,monospace\""


def t(o, x, y, s, size, fill=LABEL, w=600, anchor="middle", font=F):
    o.append(f'<text x="{x:.1f}" y="{y:.1f}" text-anchor="{anchor}" {font} font-size="{size}" font-weight="{w}" '
             f'fill="{fill}" letter-spacing=".03em">{s}</text>')


def knob(o, x, y, r, name, job, col=DIM):
    o.append(f'<circle cx="{x}" cy="{y}" r="{r+5}" fill="{TRAY}"/><circle cx="{x}" cy="{y}" r="{r}" fill="{KNOB}" '
             f'stroke="#45484d" stroke-width="2"/>')
    o.append(f'<line x1="{x}" y1="{y-r+5}" x2="{x}" y2="{y-r+15}" stroke="{LABEL}" stroke-width="3" stroke-linecap="round"/>')
    t(o, x, y - r - 12, name, 16)
    for k, line in enumerate(job.split("|")):
        t(o, x, y + r + 22 + k * 17, line, 15, col, 700)


def button(o, x, y, w, h, name, job, col):
    o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="9" fill="{BTNC}" stroke="#4a4d52" stroke-width="1.5"/>')
    t(o, x + w / 2, y + 18, name, 12, DIM)
    lines = job.split("|")
    for k, line in enumerate(lines):
        t(o, x + w / 2, y + h - 10 - (len(lines) - 1 - k) * 14, line, 13, col, 700)


def screen(o, x, y, s):
    """the PLAY page as xchord draws it (a mockup: layout after FM1-xchord's ui, example D minor, white-key mode)"""
    o.append(f'<rect x="{x}" y="{y}" width="236" height="236" rx="26" fill="#0d0e10"/>')
    X, Y = x + 18, y + 18
    o.append(f'<rect x="{X}" y="{Y}" width="200" height="200" fill="#000000"/>')
    t(o, X + 8, Y + 18, "P3 WHITE", 13, "#ffffff", 700, "start", MONO)
    t(o, X + 192, Y + 18, "D minor", 13, "#ffe14d", 700, "end", MONO)
    o.append(f'<line x1="{X+8}" y1="{Y+27}" x2="{X+192}" y2="{Y+27}" stroke="#ffffff" stroke-width="1.5"/>')
    t(o, X + 100, Y + 80, "Dm9 (i)", 42, "#ffe14d", 800, "middle", F)
    t(o, X + 100, Y + 104, "ROOT  OCT −1  9", 14, "#ffffff", 700, "middle", MONO)
    t(o, X + 100, Y + 123, "D3 F3 A3 C4 E4", 13, "#ffffff", 600, "middle", MONO)
    # the small keyboard map: 16 white keys, lit = in the scale
    kx, ky, kw = X + 8, Y + 136, 184 / 16
    inscale = set(range(16))                     # white-key mode: every white key plays
    for i in range(16):
        lit = "#ffffff" if i in inscale else "#3a3e46"
        if i == 0:
            lit = "#ffe14d"
        o.append(f'<rect x="{kx+i*kw+1:.1f}" y="{ky}" width="{kw-2:.1f}" height="22" rx="2" fill="{lit}"/>')
    for a in (0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14):
        col = "#9fd0ff" if a in (2, 11) else "#2a2d33"   # (the armed / stored 9 and oct −)
        o.append(f'<rect x="{kx+(a+1)*kw-3.5:.1f}" y="{ky-1}" width="7" height="13" rx="1.5" fill="{col}"/>')
    t(o, X + 8, Y + 188, "A  CC1 64  74 90  71 30  11 127", 10.5, "#ffffff", 700, "start", MONO)


def panel():
    o = [f'<rect x="4" y="4" width="992" height="672" rx="44" fill="{BODY}"/>']
    knob(o, 105, 92, 24, "MASTER", "Sound vol.", SET)
    knob(o, 215, 92, 24, "SELECT", "Preset 1–16", CHORD)
    knob(o, 105, 206, 24, "PRESETS", "Scale (16)", CHORD)
    knob(o, 215, 206, 24, "ALGORITHM", "Root C…B", CHORD)
    jobs = [("KNOB 1", "CC 1 · 7", "Complexity", "Channel"), ("KNOB 2", "CC 74 · 10", "Inversion", "Light 1–4"),
            ("KNOB 3", "CC 71 · 91", "Octave", "Strum ±ms"), ("KNOB 4", "CC 11 · 93", "Sus", "Screen")]
    for i, (n, perf, play, setup) in enumerate(jobs):
        x = 610 + i * 104
        o.append(f'<circle cx="{x}" cy="{92}" r="27" fill="{TRAY}"/><circle cx="{x}" cy="92" r="22" fill="{KNOB}" '
                 f'stroke="#45484d" stroke-width="2"/><line x1="{x}" y1="75" x2="{x}" y2="85" stroke="{LABEL}" '
                 f'stroke-width="3" stroke-linecap="round"/>')
        t(o, x, 58, n, 15)
        t(o, x, 134, perf, 13, MOD, 700)
        t(o, x, 150, play, 13, CHORD, 700)
        t(o, x, 166, setup, 12, SET, 600)
    t(o, 870, 172, "", 1)
    screen(o, 300, 44, None)
    o.append(f'<rect x="58" y="262" width="210" height="66" rx="14" fill="{TRAY}"/>')
    button(o, 72, 270, 82, 50, "OCT−", "All −1 oct", OCT)
    button(o, 170, 270, 82, 50, "OCT+", "All +1 oct", OCT)
    o.append(f'<rect x="568" y="178" width="400" height="148" rx="18" fill="{TRAY}"/>')
    row1 = [("FX", "Setup|Vel · Sound", SET), ("SEL", "Edit|on/off", CHORD), ("ENV", "CC no.|A · B", MOD),
            ("LFO", "Hold", MOD), ("EDIT", "Channel|−", SET), ("GLO", "Channel|+", SET)]
    row2 = [("HOME", "Perform|A · B", MOD), ("SAVE", "Save|preset", CHORD), ("ARP", "Mode", CHORD),
            ("SEQ", "Sequencer", CHORD), ("PLAY", "Seq|start/stop", CHORD), ("REC", "All|notes off", CLR)]
    for i in range(6):
        button(o, 578 + i * 65, 188, 60, 60, *row1[i])
        button(o, 578 + i * 65, 258, 60, 60, *row2[i])
    # the keys: white-key mode in D minor
    x0, y0, w, h = 36, 352, 928, 300
    o.append(f'<rect x="{x0}" y="{y0}" width="{w}" height="{h}" rx="18" fill="{TRAY}"/>')
    pitch = (w - 24) / 16
    kw = pitch * 0.8
    whites = [("Dm", "i"), ("Edim", "ii°"), ("F", "III"), ("Gm", "iv"), ("Am", "v"), ("B♭", "VI"), ("C", "VII"),
              ("Dm", "i ↑"), ("Edim", "ii° ↑"), ("F", "III ↑"), ("Gm", "iv ↑"), ("Am", "v ↑"), ("B♭", "VI ↑"),
              ("C", "VII ↑"), ("Dm", "i ↑↑"), ("Edim", "ii° ↑↑")]
    names = ["F3", "G3", "A3", "B3", "C4", "D4", "E4", "F4", "G4", "A4", "B4", "C5", "D5", "E5", "F5", "G5"]
    wy, wh = y0 + h * 0.45, h * 0.5
    for i, (c, deg) in enumerate(whites):
        x = x0 + 12 + i * pitch + (pitch - kw) / 2
        fill = "#f2d28c" if i in (0, 7, 14) else "#dedcd4"   # (the I keys light brighter)
        o.append(f'<rect x="{x:.1f}" y="{wy:.1f}" width="{kw:.1f}" height="{wh:.1f}" rx="{kw/2:.1f}" fill="{fill}"/>')
        t(o, x + kw / 2, wy + wh * 0.52, c, 14 if len(c) < 4 else 12, "#1d1a12", 700)
        t(o, x + kw / 2, wy + wh * 0.52 + 17, deg, 12, "#5b5546", 700)
        t(o, x + kw / 2, wy + wh - 12, names[i], 10, "#8a8576", 600)
    blacks = {0: ("triad", "(6)", MOD), 1: ("7", "", MOD), 2: ("9", "", MOD), 4: ("11", "", MOD), 5: ("add11", "", MOD),
              7: ("1st", "inv", OCT), 8: ("2nd", "inv", OCT), 9: ("3rd", "inv", OCT), 11: ("oct", "−", OCT),
              12: ("oct", "+", OCT), 14: ("clear", "all", CLR)}   # (0.2: inversions direct, octave on C#5 / D#5)
    by, bh = y0 + h * 0.06, h * 0.35
    for a, (l1, l2, col) in blacks.items():
        x = x0 + 12 + (a + 1) * pitch - kw / 2
        o.append(f'<rect x="{x:.1f}" y="{by:.1f}" width="{kw:.1f}" height="{bh:.1f}" rx="{kw/2:.1f}" fill="#16171a" '
                 f'stroke="{col}" stroke-width="2"/>')
        t(o, x + kw / 2, by + bh * 0.48, l1, 12.5 if len(l1) < 5 else 11, col, 700)
        if l2:
            t(o, x + kw / 2, by + bh * 0.48 + 15, l2, 11, col, 600)
    # group captions over the black keys
    def brace(a0, a1, text, col):
        xa = x0 + 12 + (a0 + 1) * pitch - kw / 2
        xb = x0 + 12 + (a1 + 1) * pitch + kw / 2
        o.append(f'<line x1="{xa:.1f}" y1="{y0-9}" x2="{xb:.1f}" y2="{y0-9}" stroke="{col}" stroke-width="2"/>')
        t(o, (xa + xb) / 2, y0 - 15, text, 12, col, 700)
    brace(0, 5, "COMPLEXITY", MOD)
    brace(7, 9, "INVERSION", OCT)
    brace(11, 12, "OCTAVE", OCT)
    brace(14, 14, "CLEAR", CLR)
    return ('<svg viewBox="0 0 1000 680" xmlns="http://www.w3.org/2000/svg" role="img" aria-labelledby="xp-t">'
            '<title id="xp-t">The FM-1 panel with FM1-xchord\'s job on every control, white-key mode in D minor</title>'
            + "".join(o) + "</svg>")


def strip(mode):
    """the 27 keys in one mode, D minor: lit keys, what each sends"""
    o = []
    w, pitch = 960, 960 / 16
    kw = pitch * 0.82
    dmin = {"F", "G", "A", "A#", "C", "D", "E"}
    wn = ["F", "G", "A", "B", "C", "D", "E", "F", "G", "A", "B", "C", "D", "E", "F", "G"]
    bn = {0: "F#", 1: "G#", 2: "A#", 4: "C#", 5: "D#", 7: "F#", 8: "G#", 9: "A#", 11: "C#", 12: "D#", 14: "F#"}
    chord = {"F": ("F", "III"), "G": ("Gm", "iv"), "A": ("Am", "v"), "A#": ("B♭", "VI"), "C": ("C", "VII"),
             "D": ("Dm", "i"), "E": ("Edim", "ii°")}
    deg = {"D": "1", "E": "2", "F": "3", "G": "4", "A": "5", "A#": "6", "C": "7"}
    for i, n in enumerate(wn):
        lit = n in dmin
        x = i * pitch + (pitch - kw) / 2
        fill = "var(--key-lit)" if lit else "var(--key-dark)"
        o.append(f'<rect x="{x:.1f}" y="62" width="{kw:.1f}" height="78" rx="8" fill="{fill}"/>')
        if lit:
            a, b = chord[n] if mode == "scale" else ((n, deg[n]) if mode == "notes" else ("", ""))
            o.append(f'<text x="{x+kw/2:.1f}" y="100" text-anchor="middle" class="kl">{a}</text>'
                     f'<text x="{x+kw/2:.1f}" y="120" text-anchor="middle" class="kd">({b})</text>')
    for a, n in bn.items():
        lit = n in dmin
        x = (a + 1) * pitch - kw / 2
        fill = "var(--key-lit)" if lit else "var(--key-dark)"
        o.append(f'<rect x="{x:.1f}" y="4" width="{kw:.1f}" height="52" rx="8" fill="{fill}" stroke="var(--bg)" stroke-width="2"/>')
        if lit:
            a1, b1 = chord[n] if mode == "scale" else (n.replace("A#", "B♭"), deg[n])
            o.append(f'<text x="{x+kw/2:.1f}" y="27" text-anchor="middle" class="kl">{a1}</text>'
                     f'<text x="{x+kw/2:.1f}" y="45" text-anchor="middle" class="kd">({b1})</text>')
    return (f'<svg viewBox="0 0 {w} 144" xmlns="http://www.w3.org/2000/svg" role="img" aria-label="The keys in {mode} '
            f'mode, D minor">' + "".join(o) + "</svg>")


page = (HERE / "template.html").read_text(encoding="utf-8")
page = page.replace("<!--PANEL-->", panel()).replace("<!--STRIP_SCALE-->", strip("scale")).replace("<!--STRIP_NOTES-->", strip("notes"))
# the SEQ page as the firmware draws it (fm1-emu, cropped by logs/crop_seq.py), inlined so the page stays one file
for mark, png, alt in (("SEQ_SHOT", "seq.png", "The sequencer page: step 1 held with length 8, steps 1 to 8 marked"),
                       ("SEQ_VEL_SHOT", "seq_vel.png", "The sequencer page while K3 turns: VEL: 98 on step 1")):
    b64 = base64.b64encode((HERE / png).read_bytes()).decode("ascii")
    page = page.replace(f"<!--{mark}-->", f'<img class="shot" src="data:image/png;base64,{b64}" width="480" '
                        f'height="480" alt="{alt}">')
(HERE / "index.html").write_text(page, encoding="utf-8")
print("ok", len(page))
