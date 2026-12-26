"""Writes the README figures (assets/*.svg). Standard library only.

    python tools/readme_assets/gen_assets.py

One look for all of them: warm black, bone lines, one amber signal. Headings are a 5x7 dot matrix drawn as paths, so no
figure depends on a font being installed. The wordmark comes from logo_grid.txt (see sample_logo.py). The animations are
plain CSS inside each file and stop for people who ask their system for reduced motion.

Languages: the English figures go to assets/, and for every i18n/<lang>.json next to this file a translated set goes to
assets/i18n/<lang>/. A json file maps an English string of a figure to its translation; a string that is not in it stays
as it is. `--keys` writes i18n/keys.json, every string the figures draw, to translate from.
"""
import json, os, sys, unicodedata

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "assets")
LANG, STR, USED = None, {}, []


def t(s):
    """The string in the language being drawn."""
    if s not in USED: USED.append(s)
    return STR.get(s, s)


def out_dir():
    d = OUT if not LANG else os.path.join(OUT, "i18n", LANG)
    os.makedirs(d, exist_ok=True)
    return d


def tw(text, size, ls=0.0):
    """Estimated width of a text in the monospace stack: Chinese and Japanese letters are a full em wide."""
    return sum(size * (1.0 if unicodedata.east_asian_width(c) in "WF" else 0.62) + ls for c in text)

W = 860
BG, PANEL, LINE, DIM, MUTE, SOFT, INK = "#0b0a09", "#121110", "#2c2924", "#4d4840", "#8f877a", "#cfc8b8", "#ece6d8"
AMBER, HOT = "#ffa51f", "#ff4b2b"
MONO = "ui-monospace,SFMono-Regular,'SF Mono','Cascadia Mono','Segoe UI Mono',Menlo,Consolas,'Liberation Mono','Noto Sans Mono CJK SC','PingFang SC','Hiragino Sans','Microsoft YaHei','Yu Gothic',monospace"
CJK = "'PingFang SC','Hiragino Sans','Microsoft YaHei','Yu Gothic','Noto Sans CJK SC','Noto Sans CJK JP',sans-serif"
ACCENTS = {"\u0301": ["...#.", "..#.."], "\u0300": [".#...", "..#.."], "\u0303": [".##.#", "#.##."], "\u0302": ["..#..", ".#.#."],
           "\u0308": [".#.#.", "....."]}

FONT = {
    "A": ".###. #...# #...# ##### #...# #...# #...#", "B": "####. #...# #...# ####. #...# #...# ####.",
    "C": ".###. #...# #.... #.... #.... #...# .###.", "D": "####. #...# #...# #...# #...# #...# ####.",
    "E": "##### #.... #.... ####. #.... #.... #####", "F": "##### #.... #.... ####. #.... #.... #....",
    "G": ".###. #...# #.... #.### #...# #...# .###.", "H": "#...# #...# #...# ##### #...# #...# #...#",
    "I": ".###. ..#.. ..#.. ..#.. ..#.. ..#.. .###.", "J": "..### ...#. ...#. ...#. ...#. #..#. .##..",
    "K": "#...# #..#. #.#.. ##... #.#.. #..#. #...#", "L": "#.... #.... #.... #.... #.... #.... #####",
    "M": "#...# ##.## #.#.# #.#.# #...# #...# #...#", "N": "#...# ##..# #.#.# #..## #...# #...# #...#",
    "O": ".###. #...# #...# #...# #...# #...# .###.", "P": "####. #...# #...# ####. #.... #.... #....",
    "Q": ".###. #...# #...# #...# #.#.# #..#. .##.#", "R": "####. #...# #...# ####. #.#.. #..#. #...#",
    "S": ".#### #.... #.... .###. ....# ....# ####.", "T": "##### ..#.. ..#.. ..#.. ..#.. ..#.. ..#..",
    "U": "#...# #...# #...# #...# #...# #...# .###.", "V": "#...# #...# #...# #...# #...# .#.#. ..#..",
    "W": "#...# #...# #...# #.#.# #.#.# ##.## #...#", "X": "#...# #...# .#.#. ..#.. .#.#. #...# #...#",
    "Y": "#...# #...# .#.#. ..#.. ..#.. ..#.. ..#..", "Z": "##### ....# ...#. ..#.. .#... #.... #####",
    "0": ".###. #...# #..## #.#.# ##..# #...# .###.", "1": "..#.. .##.. ..#.. ..#.. ..#.. ..#.. .###.",
    "2": ".###. #...# ....# ...#. ..#.. .#... #####", "3": "####. ....# ....# .###. ....# ....# ####.",
    "4": "...#. ..##. .#.#. #..#. ##### ...#. ...#.", "5": "##### #.... ####. ....# ....# #...# .###.",
    "6": ".###. #.... #.... ####. #...# #...# .###.", "7": "##### ....# ...#. ..#.. .#... .#... .#...",
    "8": ".###. #...# #...# .###. #...# #...# .###.", "9": ".###. #...# #...# .#### ....# ....# .###.",
    " ": "..... ..... ..... ..... ..... ..... .....", "-": "..... ..... ..... ##### ..... ..... .....",
    ".": "..... ..... ..... ..... ..... .##.. .##..", "+": "..... ..#.. ..#.. ##### ..#.. ..#.. .....",
    "/": "....# ....# ...#. ..#.. .#... #.... #....", "_": "..... ..... ..... ..... ..... ..... #####",
    ",": "..... ..... ..... ..... .##.. .##.. .#...",
}


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def n(v):
    return ("%.2f" % v).rstrip("0").rstrip(".")


def dm_width(text, p):
    return len(text) * 6 * p - p


def dm_cells(text):
    """The dot matrix cells of a text, (letter, accent rows, cedilla) each; None when a letter has no glyph here."""
    out = []
    for ch in text.upper():
        d = unicodedata.normalize("NFD", ch)
        if d[0] not in FONT or any(m not in ACCENTS and m != "\u0327" for m in d[1:]): return None
        out.append((d[0], next((ACCENTS[m] for m in d[1:] if m in ACCENTS), None), "\u0327" in d[1:]))
    return out


def dm(text, x, y, p=3.0, fill=INK, anchor="start", extra="", maxw=None):
    """Dot matrix text. (x, y) is the top left of the first glyph, or the top right when anchor is "end". Accents sit above
    the 5x7 cell. A text with letters the matrix does not have (Chinese, Japanese) is set in the system's bold face."""
    text = t(text)
    cells = dm_cells(text)
    ex = (" " + extra) if extra else ""
    if cells is None:
        size = 7 * p * 1.1
        w = tw(text, size, 1.5)
        if maxw and w > maxw: size *= maxw / w
        a = "" if anchor == "start" else ' text-anchor="%s"' % anchor
        return '<text x="%s" y="%s" font-size="%s" font-weight="700" fill="%s" letter-spacing="1.5" font-family="%s"%s%s>%s</text>' % (
            n(x), n(y + 7 * p * 0.9), n(size), fill, CJK, a, ex, esc(text))
    if maxw and dm_width(text, p) > maxw: p = maxw / (len(text) * 6 - 1)
    w = dm_width(text, p)
    if anchor == "end": x -= w
    elif anchor == "middle": x -= w / 2
    d, out = p * 0.78, []
    dot = lambda cx, cy: out.append("M%s %sh%sv%sh-%sz" % (n(cx), n(cy), n(d), n(d), n(d)))
    for i, (ch, accent, cedilla) in enumerate(cells):
        for r, row in enumerate(FONT[ch].split() + (["..#..", ".#..."] if cedilla else [])):
            for c, bit in enumerate(row):
                if bit == "#": dot(x + (i * 6 + c) * p, y + r * p)
        for r, row in enumerate(accent or []):
            for c, bit in enumerate(row):
                if bit == "#": dot(x + (i * 6 + c) * p, y + (r - 3) * p)
    return '<path d="%s" fill="%s"%s/>' % ("".join(out), fill, ex)


def mono(x, y, text, size=10, fill=MUTE, anchor="start", weight=400, ls=0.6, extra="", maxw=None, tr=True):
    """A line of monospace text. With maxw, a text that would be wider is set smaller to fit."""
    if tr: text = t(text)
    a = "" if anchor == "start" else ' text-anchor="%s"' % anchor
    if maxw and tw(text, size, ls) > maxw:      # smaller letters and spacing: textLength and letter-spacing do not add up the same everywhere
        k = maxw / tw(text, size, ls)
        size, ls = size * k, ls * k
    return '<text x="%s" y="%s" font-size="%s" fill="%s" font-weight="%s" letter-spacing="%s"%s%s>%s</text>' % (
        n(x), n(y), n(size), fill, weight, n(ls), a, (" " + extra) if extra else "", esc(text))


def rect(x, y, w, h, stroke=LINE, fill="none", rx=3, extra=""):
    return '<rect x="%s" y="%s" width="%s" height="%s" rx="%s" fill="%s" stroke="%s"%s/>' % (
        n(x), n(y), n(w), n(h), n(rx), fill, stroke, (" " + extra) if extra else "")


def line(d, stroke=LINE, width=1, extra=""):
    return '<path d="%s" fill="none" stroke="%s" stroke-width="%s"%s/>' % (d, stroke, n(width), (" " + extra) if extra else "")


def pulse(d, dur=2.6, delay=0.0, length=420, color=AMBER, dash=12):
    """A short bright dash that runs along the path d, over a dim copy of it."""
    return (line(d, DIM) +
            '<path d="%s" fill="none" stroke="%s" stroke-width="1.6" stroke-linecap="round" stroke-dasharray="%s %s" '
            'style="--o:%s;animation:run %ss linear %ss infinite" stroke-dashoffset="%s" filter="url(#glow)"/>'
            % (d, color, dash, length, length + dash, n(dur), n(delay), length + dash))


def chips(x, y, labels, size=9.5, h=22, gap=7, pad=9, stroke=LINE, fill=SOFT, special=None, maxx=None):
    """A row of small boxes. Returns (svg, right edge). `special` is the label drawn dashed in amber."""
    out = []
    for lab in labels:
        w = tw(t(lab), size * 1.064) + pad * 2
        if lab == special:
            out.append(rect(x, y, w, h, AMBER, rx=2, extra='stroke-dasharray="3 3"'))
            out.append(mono(x + w / 2, y + h / 2 + size * 0.36, lab, size, AMBER, "middle"))
        else:
            out.append(rect(x, y, w, h, stroke, PANEL, rx=2))
            out.append(mono(x + w / 2, y + h / 2 + size * 0.36, lab, size, fill, "middle"))
        x += w + gap
    if maxx and x - gap > maxx: print("  ! %s: a row of boxes ends at %d, past %d: %s" % (LANG or "en", x - gap, maxx, t(labels[0])))
    return "".join(out), x - gap


def corners(h, m=12, s=14, color=AMBER):
    c = []
    for (cx, cy, dx, dy) in ((m, m, 1, 1), (W - m, m, -1, 1), (m, h - m, 1, -1), (W - m, h - m, -1, -1)):
        c.append("M%s %sh%sM%s %sv%s" % (n(cx), n(cy), n(dx * s), n(cx), n(cy), n(dy * s)))
    return line("".join(c), color, 1.4)


def figure(name, h, body, title=None, tag=None, label=""):
    head = []
    if title: head.append(dm(title, 34, 30, 2.6, maxw=560))
    if tag: head.append(mono(W - 34, 43, tag, 8.5, MUTE, "end", ls=2))
    svg = (
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" width="%d" height="%d" role="img" aria-label="%s" font-family="%s">'
        '<style>@keyframes run{from{stroke-dashoffset:var(--o)}to{stroke-dashoffset:0}}'
        '@keyframes cyc{0%%{opacity:0}1.5%%{opacity:1}20%%{opacity:1}21.5%%{opacity:0}100%%{opacity:0}}'
        '@keyframes lit{0%%,100%%{opacity:0}4%%,14%%{opacity:1}22%%{opacity:0}}'
        '@keyframes sweep{from{transform:translateY(-14px)}to{transform:translateY(var(--h))}}'
        '@keyframes blink{0%%,60%%{opacity:1}61%%,100%%{opacity:.25}}'
        '@media (prefers-reduced-motion:reduce){*{animation:none!important}}</style>'
        '<defs><pattern id="grid" width="20" height="20" patternUnits="userSpaceOnUse"><rect x="0" y="0" width="1" height="1" fill="#211f1b"/></pattern>'
        '<filter id="glow" x="-50%%" y="-50%%" width="200%%" height="200%%"><feGaussianBlur stdDeviation="1.6" result="b"/>'
        '<feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter></defs>'
        '<rect width="%d" height="%d" rx="14" fill="%s"/><rect x="1" y="1" width="%d" height="%d" rx="13" fill="url(#grid)" stroke="%s"/>'
        % (W, h, W, h, esc(label), MONO, W, h, BG, W - 2, h - 2, LINE)
    ) + corners(h) + "".join(head) + body + "</svg>\n"
    with open(os.path.join(out_dir(), name), "w", encoding="utf-8", newline="\n") as f:
        f.write(svg)
    print("%-26s %6d bytes" % (name, len(svg.encode("utf-8"))))


def logo_runs(x, y, width, every=4, fill_ratio=0.62):
    """The wordmark as scan lines. Returns (path data, height)."""
    grid = [l for l in open(os.path.join(HERE, "logo_grid.txt")).read().split("\n") if l]
    cols = len(grid[0]); s = width / cols
    top = next(i for i, l in enumerate(grid) if "#" in l)
    bot = max(i for i, l in enumerate(grid) if "#" in l)
    left = min(l.index("#") for l in grid if "#" in l)
    right = max(l.rindex("#") for l in grid if "#" in l)
    s = width / (right - left + 1)
    out, bar = [], every * s * fill_ratio
    for r in range(top, bot + 1, every):
        row, c = grid[r], left
        while c <= right:
            if row[c] == "#":
                e = c
                while e <= right and row[e] == "#": e += 1
                out.append("M%s %sh%sv%sh-%sz" % (n(x + (c - left) * s), n(y + (r - top) * s), n((e - c) * s), n(bar), n((e - c) * s)))
                c = e
            else:
                c += 1
    return "".join(out), (bot - top + 1) * s


# ---------------------------------------------------------------------------------------------------------- hero

def hero():
    h, cy = 340, 190
    b = [dm("ANY CONSOLE IN", 40, 34, 2.6, maxw=372), dm("EVERY DEVICE OUT", 820, 34, 2.6, anchor="end", maxw=372)]
    b.append(line("M40 62H276M584 62H820", LINE))

    lw, lx = 256, 302
    runs, lh = logo_runs(lx, cy - 40, lw)
    ly = cy - lh / 2
    runs, lh = logo_runs(lx, ly, lw)

    sources = [("MICROSOFT", "WINDOWS · XBOX · XBOX 360 · XBOX ONE"), ("SONY", "PS1 · PS2 · PS3 · PS4 · PSP"),
               ("NINTENDO", "N64 · GAMECUBE · WII · WII U · SWITCH"), ("NINTENDO HANDHELD", "GB · GBC · GBA · DS · 3DS"),
               ("SEGA", "SATURN · DREAMCAST")]
    ys = [102, 146, 190, 234, 278]
    for i, ((maker, machines), y) in enumerate(zip(sources, ys)):
        b.append(mono(40, y - 5, maker, 7.5, MUTE, ls=2, maxw=225))
        b.append(mono(40, y + 9, machines, 9.5, INK, ls=0.3))
        b.append(rect(270, y - 3, 6, 6, AMBER, BG, rx=0))
        d = "M276 %dH286V%dH%d" % (y, cy, lx - 6) if y != cy else "M276 %dH%d" % (y, lx - 6)
        b.append(pulse(d, 2.8, i * 0.56, 150))

    devices = [("WINDOWS", "x64"), ("LINUX", "x86-64 · arm64"), ("STEAM DECK", "SteamOS"), ("ANDROID", "arm64"),
               ("iOS", "arm64"), ("macOS", "arm64 · x86-64")]
    ys = [80, 124, 168, 212, 256, 300]
    rx = lx + lw + 6
    for i, ((name, arch), y) in enumerate(zip(devices, ys)):
        b.append(pulse("M%d %dH574V%dH584" % (rx, cy, y), 2.8, 1.4 + i * 0.47, 150))
        b.append(rect(584, y - 3, 6, 6, AMBER, BG, rx=0))
        b.append(mono(600, y + 4, name, 11, INK, weight=700, ls=1.2))
        b.append(mono(820, y + 4, arch, 8.5, MUTE, "end", ls=0.6))

    b.append('<clipPath id="wm"><path d="%s"/></clipPath>' % runs)
    b.append('<path d="%s" fill="%s"/>' % (runs, INK))
    b.append('<g clip-path="url(#wm)"><rect x="%d" y="%s" width="%d" height="14" fill="%s" style="--h:%spx;animation:sweep 5s linear infinite"/></g>'
             % (lx, n(ly), lw, AMBER, n(lh + 14)))
    b.append(line("M%d %sh10M%d %sh-10M%d %sh10M%d %sh-10" % (lx - 6, n(ly - 14), lx + lw + 6, n(ly - 14), lx - 6, n(ly + lh + 12), lx + lw + 6, n(ly + lh + 12)), DIM))
    b.append(mono(lx + lw / 2, ly - 22, "4E 55 45", 8, MUTE, "middle", ls=3))
    b.append(mono(lx + lw / 2 + 4, ly + lh + 32, "RUNTIME", 10, AMBER, "middle", weight=700, ls=9))
    b.append(mono(lx + lw / 2, 316, "NO EMULATOR · NO ORIGINAL HARDWARE", 8, MUTE, "middle", ls=2.4, maxw=266))
    figure("hero.svg", h, "".join(b), label="Any console in, every device out: NUE Engine between the consoles games were written for and the devices they run on")


# --------------------------------------------------------------------------------------------------------- stack

def slab(x, y, w, h, idx, title, sub, stroke=LINE, dashed=False, title_fill=INK):
    out = [rect(x, y, w, h, stroke, PANEL, rx=4, extra='stroke-dasharray="5 4"' if dashed else "")]
    ty = y + (23 if h < 50 else 20)
    out.append(mono(x + 14, ty, idx, 8.5, AMBER, weight=700, ls=1.5))
    out.append(mono(x + 40, ty, title, 11, title_fill, weight=700, ls=1.8, maxw=240))
    out.append(mono(x + w - 14, ty, sub, 8.5, MUTE, "end", ls=0.5, maxw=330))
    return "".join(out)


def stack():
    h, x, w = 540, 170, 650
    b = []
    b.append(slab(x, 88, w, 38, "L3", "RECOMPILED GAME", "the game's code as C or C++, and its own patches", dashed=True))
    b.append(slab(x, 142, w, 152, "L2", "LEGACY ABI", "one layer per console"))
    c, _ = chips(x + 14, 174, ["WINDOWS", "XBOX", "XBOX 360", "XBOX ONE", "PLAYSTATION", "PS2", "PS3", "PS4", "PSP"], maxx=x + w - 12); b.append(c)
    c, _ = chips(x + 14, 202, ["N64", "GAMECUBE", "WII", "WII U", "SWITCH", "GAME BOY", "GBC", "GBA", "DS", "3DS"], maxx=x + w - 12); b.append(c)
    c, _ = chips(x + 14, 230, ["SATURN", "DREAMCAST", "+ THE NEXT ONE"], special="+ THE NEXT ONE", maxx=x + w - 12); b.append(c)
    b.append(mono(x + 14, 277, "EVERY LAYER SHARES", 8.5, MUTE, ls=1.6, maxw=118))
    c, _ = chips(x + 140, 262, ["GUEST MEMORY", "RECOMPILERS", "TRACE AND REPLAY"], stroke=DIM, fill=MUTE); b.append(c)
    b.append(slab(x, 310, w, 92, "L1", "NATIVE ABI", "stable C API with a C++ wrapper"))
    c, _ = chips(x + 14, 342, ["CORE", "WINDOW", "INPUT", "AUDIO", "STORAGE", "POWER", "MEMORY"], maxx=x + w - 12); b.append(c)
    c, _ = chips(x + 14, 370, ["GRAPHICS", "UPSCALING", "TEXTURES", "LIFECYCLE", "DIAGNOSTICS"], maxx=x + w - 12); b.append(c)
    b.append(slab(x, 418, w, 64, "L0", "PLATFORM LAYERS", "native on each system"))
    c, _ = chips(x + 14, 448, ["WINDOWS", "LINUX", "STEAM DECK", "ANDROID", "iOS", "macOS"], maxx=x + w - 12); b.append(c)
    b.append(line("M%d 498H%d" % (x, x + w), LINE, extra='stroke-dasharray="2 5"'))
    b.append(mono(x + w / 2, 513, "SDL3  ·  bgfx  ·  THE OPERATING SYSTEM", 8.5, MUTE, "middle", ls=2.4, maxw=780))
    # who owns what
    b.append(line("M150 88h-8v38h8", DIM)); b.append(mono(134, 105, "YOUR", 8.5, MUTE, "end", ls=2, maxw=98)); b.append(mono(134, 116, "PROJECT", 8.5, MUTE, "end", ls=2, maxw=98))
    b.append(line("M150 142h-8v340h8", AMBER)); b.append(mono(134, 308, "NUE", 8.5, AMBER, "end", weight=700, ls=2, maxw=98)); b.append(mono(134, 320, "ENGINE", 8.5, AMBER, "end", weight=700, ls=2, maxw=98))
    # a call going down
    b.append(pulse("M%d 88V498" % (x + w + 16), 3.4, 0, 410))
    b.append(pulse("M%d 88V498" % (x + w + 16), 3.4, 1.7, 410))
    figure("runtime-stack.svg", h, "".join(b), "THE STACK", "FIG.02 / RUNTIME", "The NUE Engine stack: the recompiled game on top of one legacy layer per console, the native ABI and the platform layers")


# ----------------------------------------------------------------------------------------------------- platforms

def platforms():
    h = 408
    cards = [("WINDOWS", "x64 · x86", ["Game Mode and power throttling", "WASAPI audio", "DPI and multi-monitor", "Minidumps and ETW"]),
             ("LINUX", "x86-64 · arm64", ["X11 and Wayland", "PipeWire audio", "GameMode", "XDG paths"]),
             ("STEAM DECK", "SteamOS", ["gamescope", "TDP and refresh rate", "Steam Runtime and Flatpak", "SteamOS hooks"]),
             ("ANDROID", "arm64", ["Vulkan", "GameManager and ADPF", "Thermal and memory events", "AAR for Gradle projects"]),
             ("IOS", "arm64", ["Metal view", "Game Mode", "Controllers and documents", "Memory pressure, os_log"]),
             ("MACOS", "arm64 · x86-64", ["Metal", "Game Mode", "Core Audio", "Game controllers"])]
    b, cw, ch = [], 256, 150
    for i, (name, arch, items) in enumerate(cards):
        x, y = 34 + (i % 3) * (cw + 12), 74 + (i // 3) * (ch + 14)
        b.append(rect(x, y, cw, ch, LINE, PANEL, rx=4))
        b.append(line("M%d %dh18M%d %dv18" % (x, y, x, y), AMBER, 1.4))
        b.append(mono(x + 16, y + 24, "%02d" % (i + 1), 8.5, AMBER, weight=700, ls=1.5))
        b.append(mono(x + cw - 16, y + 24, arch, 8.5, MUTE, "end", ls=0.6))
        b.append(dm(name, x + 16, y + 36, 2.4, maxw=cw - 32))
        b.append(line("M%d %dH%d" % (x + 16, y + 64, x + cw - 16), LINE))
        for k, it in enumerate(items):
            yy = y + 84 + k * 17
            b.append('<rect x="%d" y="%d" width="4" height="4" fill="%s" style="animation:blink 4s steps(1) %ss infinite"/>' % (x + 16, yy - 6, AMBER, n((i * 4 + k) * 0.31)))
            b.append(mono(x + 28, yy, it, 10, SOFT, ls=0.2, maxw=cw - 44))
    figure("native-systems.svg", h, "".join(b), "NATIVE ON EVERY SYSTEM", "FIG.03 / TARGETS", "Native services NUE uses on Windows, Linux, Steam Deck, Android, iOS and macOS")


# -------------------------------------------------------------------------------------------------- legacy layers

def legacy_layers():
    h, x, w = 430, 150, 560
    states = [("WINDOWS GAME", "legacy_d3d9", "DIRECT3D 9 · WIN32 · DIRECTSOUND · DIRECTINPUT"),
              ("XBOX 360 GAME", "legacy_x360", "POWERPC · XENON GPU · XMA AUDIO · KERNEL"),
              ("XBOX ONE GAME", "legacy_xone", "X86-64 · DIRECT3D 11.X · WINRT · AUDIO PROCESSOR"),
              ("PLAYSTATION 4 GAME", "legacy_ps4", "X86-64 · GNM · ORBIS KERNEL · AJM AUDIO"),
              ("NINTENDO 64 GAME", "legacy_n64", "MIPS · RDP DISPLAY LISTS · AUDIO MICROCODE")]
    T = 3.0 * len(states)
    b = [rect(x, 74, w, 62, LINE, PANEL, rx=4, extra='stroke-dasharray="5 4"')]
    b.append(mono(x + 16, 94, "THE GAME", 8.5, MUTE, ls=2))
    b.append(rect(x, 152, w, 86, AMBER, PANEL, rx=4, extra='filter="url(#glow)"'))
    b.append(rect(x, 152, w, 86, AMBER, PANEL, rx=4))
    b.append(mono(x + 16, 172, "LEGACY LAYER", 8.5, AMBER, weight=700, ls=2))
    for i, (game, layer, parts) in enumerate(states):
        st = 'style="opacity:0;animation:cyc %ss linear %ss infinite"' % (n(T), n(i * 3.0))
        b.append("<g %s>" % st)
        b.append(dm(game, x + 16, 104, 2.6, maxw=w - 32))
        b.append(mono(x + 16, 204, layer, 17, INK, weight=700, ls=0.5))
        b.append(mono(x + 16, 224, parts, 8.5, SOFT, ls=1.1, maxw=w - 32))
        b.append("</g>")
        # selector on the left
        sy = 160 + i * 15
        b.append(rect(x - 34, sy, 14, 5, DIM, "none", rx=0))
        b.append('<rect x="%d" y="%d" width="14" height="5" fill="%s" %s/>' % (x - 34, sy, AMBER, st))
    b.append(rect(x, 254, w, 62, LINE, PANEL, rx=4))
    b.append(mono(x + 16, 274, "NATIVE ABI", 8.5, MUTE, ls=2))
    c, _ = chips(x + 16, 284, ["CORE", "WINDOW", "INPUT", "AUDIO", "STORAGE", "GRAPHICS", "TEXTURES", "POWER"], size=8.5, h=20, gap=6, pad=7, maxx=x + w - 12); b.append(c)
    b.append(rect(x, 332, w, 62, LINE, PANEL, rx=4))
    b.append(mono(x + 16, 352, "PLATFORM LAYERS", 8.5, MUTE, ls=2))
    c, _ = chips(x + 16, 362, ["WINDOWS", "LINUX + STEAMOS", "ANDROID", "iOS", "macOS"], size=8.5, h=20, gap=6, pad=7, maxx=x + w - 12); b.append(c)
    # what changes, what stays
    r = x + w + 14
    b.append(line("M%d 152h8v86h-8" % r, AMBER)); b.append(mono(r + 16, 191, "THE ONLY PART", 8.5, AMBER, weight=700, ls=1.6, maxw=100)); b.append(mono(r + 16, 203, "WRITTEN AGAIN", 8.5, AMBER, weight=700, ls=1.6, maxw=100))
    b.append(line("M%d 254h8v140h-8" % r, DIM)); b.append(mono(r + 16, 321, "SHARED BY", 8.5, MUTE, ls=1.6, maxw=100)); b.append(mono(r + 16, 333, "EVERY CONSOLE", 8.5, MUTE, ls=1.6, maxw=100))
    b.append(pulse("M%d 136V152M%d 238V254M%d 316V332" % (x + w / 2, x + w / 2, x + w / 2), 1.6, 0, 60, dash=8))
    figure("legacy-layers.svg", h, "".join(b), "ONE LAYER PER CONSOLE", "FIG.01 / SOURCES", "The legacy layer changes with the console a game came from while the native ABI and the platform layers stay the same")


# ----------------------------------------------------------------------------------------------------------- flow

def flow():
    h, y, bw, bh = 262, 86, 148, 96
    nodes = [("GAME", ["recompiled code", "DrawIndexedPrimitive()"]), ("LEGACY ABI", ["Direct3D 9 layer", "state, shader translator"]),
             ("NATIVE ABI", ["nue_gfx", "bgfx, render thread"]), ("PLATFORM", ["the system's own", "window and surface"]),
             ("GPU", ["Vulkan · Direct3D", "Metal · OpenGL ES"])]
    gap = (W - 68 - bw * 5) / 4
    T, b = 6.0, []
    for i, (name, sub) in enumerate(nodes):
        x = 34 + i * (bw + gap)
        b.append(rect(x, y, bw, bh, LINE, PANEL, rx=4))
        b.append('<rect x="%s" y="%d" width="%d" height="%d" rx="4" fill="none" stroke="%s" stroke-width="1.4" filter="url(#glow)" style="opacity:0;animation:lit %ss linear %ss infinite"/>'
                 % (n(x), y, bw, bh, AMBER, n(T), n(i * 1.0)))
        b.append(mono(x + 14, y + 22, "%02d" % (i + 1), 8.5, AMBER, weight=700, ls=1.5))
        b.append(mono(x + 14, y + 46, name, 12, INK, weight=700, ls=1.6, maxw=bw - 26))
        b.append(mono(x + 14, y + 68, sub[0], 8.8, SOFT, ls=0.1, maxw=bw - 24))
        b.append(mono(x + 14, y + 82, sub[1], 8.8, MUTE, ls=0.1, maxw=bw - 24))
        if i < 4:
            x2 = x + bw
            b.append(pulse("M%s %dH%s" % (n(x2), y + bh // 2, n(x2 + gap)), 1.0, i * 1.0 + 0.5, 60, dash=10) )
            b.append('<path d="M%s %dl-5 -4v8z" fill="%s"/>' % (n(x2 + gap), y + bh // 2, DIM))
    b.append(mono(W / 2, 222, "THE GAME CALLS THE API IT WAS WRITTEN FOR.  NUE ANSWERS IT NATIVELY.", 8.5, MUTE, "middle", ls=2.2, maxw=780))
    figure("flow.svg", h, "".join(b), "ONE CALL", "FIG.04 / SIGNAL PATH", "A Direct3D 9 call travelling from the recompiled game through the legacy ABI, the native ABI and the platform layer to the GPU")


# -------------------------------------------------------------------------------------------- reverse engineering

def reverse_engineering():
    h, y, bw, bh = 300, 88, 160, 70
    nodes = [("RECORD", "the calls a game makes"), ("TRACE", "versioned, on disk"), ("REPLAY", "with no game running"), ("COMPARE", "with the original platform")]
    gap = (W - 68 - bw * 4) / 3
    b, xs = [], []
    for i, (name, sub) in enumerate(nodes):
        x = 34 + i * (bw + gap); xs.append(x)
        b.append(rect(x, y, bw, bh, LINE, PANEL, rx=4))
        b.append('<rect x="%s" y="%d" width="%d" height="%d" rx="4" fill="none" stroke="%s" stroke-width="1.4" filter="url(#glow)" style="opacity:0;animation:lit 6s linear %ss infinite"/>'
                 % (n(x), y, bw, bh, AMBER, n(i * 1.0)))
        b.append(mono(x + 14, y + 22, "%02d" % (i + 1), 8.5, AMBER, weight=700, ls=1.5))
        b.append(mono(x + 14, y + 44, name, 12, INK, weight=700, ls=1.8, maxw=bw - 26))
        b.append(mono(x + 14, y + 60, sub, 8.6, MUTE, ls=0.1, maxw=bw - 24))
        if i < 3:
            x2 = x + bw
            b.append(pulse("M%s %dH%s" % (n(x2), y + bh // 2, n(x2 + gap)), 1.0, i * 1.0 + 0.5, 70, dash=10))
            b.append('<path d="M%s %dl-5 -4v8z" fill="%s"/>' % (n(x2 + gap), y + bh // 2, DIM))
    # the way back
    xa, xb, yb = xs[3] + bw / 2, xs[0] + bw / 2, 226
    d = "M%s %dV%dH%sV%d" % (n(xa), y + bh, yb, n(xb), y + bh)
    b.append(pulse(d, 3.0, 3.5, 900, HOT, dash=14))
    b.append('<path d="M%s %dl-4 6h8z" fill="%s"/>' % (n(xb), y + bh, HOT))
    b.append(rect(W / 2 - 150, yb - 12, 300, 24, HOT, BG, rx=2))
    b.append(mono(W / 2, yb + 3.5, "A DIFFERENCE  →  FIX THE LAYER", 9, HOT, "middle", weight=700, ls=2.2, maxw=284))
    b.append(mono(W / 2, 270, "EVERY FIX BECOMES A TEST AGAINST THE REAL MACHINE.", 8.5, MUTE, "middle", ls=2.2, maxw=780))
    figure("reverse-engineering.svg", h, "".join(b), "THE LOOP", "FIG.05 / REVERSE ENGINEERING", "The reverse engineering loop: record, trace, replay, compare, and a difference goes back to the start")


# ------------------------------------------------------------------------------------------------------- pipeline

def pipeline():
    h, y, bw, bh = 262, 80, 148, 108
    # a title is two lines, written "first|second" so that a translation can split it where its own words fall
    nodes = [("CONSOLE|GAME", "its original machine code"), ("STATIC|RECOMPILER", "translated ahead of time"),
             ("THE GAME'S|CODE", "as C or C++"), ("LINKED|AGAINST NUE", "the console it expects"),
             ("NATIVE|GAME", "on the device you hold")]
    gap = (W - 68 - bw * 5) / 4
    b = []
    for i, (name, sub) in enumerate(nodes):
        x = 34 + i * (bw + gap)
        nue = i == 3
        name = (t(name) + "|").split("|")
        b.append(rect(x, y, bw, bh, AMBER if nue else LINE, PANEL, rx=4))
        if nue: b.append(rect(x, y, bw, bh, AMBER, "none", rx=4, extra='filter="url(#glow)"'))
        b.append('<rect x="%s" y="%d" width="%d" height="%d" rx="4" fill="none" stroke="%s" stroke-width="1.4" filter="url(#glow)" style="opacity:0;animation:lit 6s linear %ss infinite"/>'
                 % (n(x), y, bw, bh, AMBER, n(i * 1.0)))
        b.append(mono(x + 14, y + 22, "%02d" % (i + 1), 8.5, AMBER, weight=700, ls=1.5))
        b.append(mono(x + 14, y + 48, name[0], 12, AMBER if nue else INK, weight=700, ls=1.6, maxw=bw - 26, tr=False))
        b.append(mono(x + 14, y + 65, name[1], 12, AMBER if nue else INK, weight=700, ls=1.6, maxw=bw - 26, tr=False))
        b.append(mono(x + 14, y + 90, sub, 8.4, MUTE, ls=0, maxw=bw - 22))
        if i < 4:
            x2 = x + bw
            b.append(pulse("M%s %dH%s" % (n(x2), y + bh // 2, n(x2 + gap)), 1.0, i * 1.0 + 0.5, 60, dash=10))
            b.append('<path d="M%s %dl-5 -4v8z" fill="%s"/>' % (n(x2 + gap), y + bh // 2, DIM))
    b.append(mono(W / 2, 226, "NO EMULATOR IN BETWEEN.  THE ORIGINAL HARDWARE IS NOT NEEDED.", 8.5, MUTE, "middle", ls=2.2, maxw=780))
    figure("pipeline.svg", h, "".join(b), "FROM CONSOLE TO NATIVE", "FIG.00 / PIPELINE", "From a console game to a native game: the static recompiler turns the game's machine code into C or C++, which is linked against NUE")


# ------------------------------------------------------------------------------------------------------ upscaling

def upscaling():
    rows = [("NUE", ["BILINEAR", "BICUBIC", "LANCZOS"]),
            ("AMD", ["CAS", "FSR 1", "FSR 2", "FSR 3", "FSR 3.1", "FSR 4", "FSR REDSTONE", "FRAME GENERATION", "ANTI-LAG 2"]),
            ("NVIDIA", ["NIS", "DLSS 1", "DLSS 2", "DLAA", "DLSS 3", "DLSS 3.5", "DLSS 4", "DLSS 4.5", "DLSS 5", "REFLEX 2", "RTX REMIX"]),
            ("INTEL", ["XESS 1", "XESS 2", "XESS 3", "FRAME GENERATION", "MULTI-FRAME GENERATION", "XE LOW LATENCY"]),
            ("QUALCOMM", ["SNAPDRAGON GSR 1", "SNAPDRAGON GSR 2", "ADRENO NEURAL FUSION"]),
            ("ARM", ["ACCURACY SUPER RESOLUTION"]),
            ("APPLE", ["METALFX SPATIAL", "METALFX TEMPORAL", "FRAME INTERPOLATION"])]
    h = 196 + len(rows) * 31 + 34
    b = []
    # what the game draws
    b.append(mono(108, 84, "THE GAME DRAWS", 8.5, MUTE, "middle", ls=2, maxw=190))
    b.append(rect(60, 94, 96, 54, INK, PANEL, rx=2))
    b.append(mono(108, 125, "1280 x 720", 9.5, INK, "middle", ls=0.6))
    # the api
    b.append(rect(310, 84, 240, 74, AMBER, PANEL, rx=4, extra='filter="url(#glow)"'))
    b.append(rect(310, 84, 240, 74, AMBER, PANEL, rx=4))
    b.append(mono(430, 112, "nue_upscale", 16, INK, "middle", weight=700, ls=0.5))
    b.append(mono(430, 130, "ONE API  ·  ONE MENU SWITCH", 8, AMBER, "middle", weight=700, ls=1.8, maxw=222))
    b.append(mono(430, 146, "QUALITY 1.0x TO 3.0x   FRAMES x2 x3 x4", 7.6, MUTE, "middle", ls=1.1, maxw=222))
    # what the screen shows: generated frames behind the rendered one
    for k, d in enumerate((18, 12, 6)):
        b.append('<rect x="%d" y="%d" width="164" height="92" rx="2" fill="none" stroke="%s" stroke-dasharray="3 3" style="animation:blink 2.4s steps(1) %ss infinite"/>'
                 % (636 + d, 70 - d + 18, AMBER, n(k * 0.4)))
    b.append(rect(636, 88, 164, 92, INK, PANEL, rx=2))
    b.append(mono(718, 110, "THE SCREEN SHOWS", 8.5, MUTE, "middle", ls=2, maxw=148))
    b.append(mono(718, 138, "3840 x 2160", 12, INK, "middle", weight=700, ls=0.8))
    b.append(mono(718, 158, "AND THE FRAMES IN BETWEEN", 7.4, AMBER, "middle", ls=1.4, maxw=148))
    b.append(pulse("M156 121H310", 1.6, 0, 170)); b.append(pulse("M550 121H636", 1.6, 0.8, 100))
    b.append('<path d="M310 121l-5 -4v8z" fill="%s"/><path d="M636 121l-5 -4v8z" fill="%s"/>' % (DIM, DIM))
    # everything behind the switch
    y0 = 206
    b.append(line("M34 %dH%d" % (y0 - 12, W - 34), LINE, extra='stroke-dasharray="2 5"'))
    for i, (who, items) in enumerate(rows):
        y = y0 + i * 31
        b.append(mono(34, y + 15, who, 9, AMBER, weight=700, ls=1.6))
        c, _ = chips(128, y, items, size=8.6, h=22, gap=6, pad=8, maxx=W - 30); b.append(c)
    figure("upscaling.svg", h, "".join(b), "DRAW SMALL, SHOW LARGE", "FIG.06 / UPSCALING",
           "One upscaling and frame generation API in front of AMD FSR, NVIDIA DLSS and RTX Remix, Intel XeSS, Qualcomm Snapdragon GSR, Arm ASR and Apple MetalFX")


# --------------------------------------------------------------------------------------------------------- badges

def badge(name, label, value):
    """A small plate for the row under the title: amber label, bone value. textLength pins the widths, whatever monospace
    font the reader's system has."""
    label, value = t(label), t(value)
    lw, vw, h = tw(label, 9, 1.12) - 1.12, tw(value, 10), 28
    div = 24 + lw + 11
    w = round(div + 11 + vw + 12)
    svg = (
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" width="%d" height="%d" role="img" aria-label="%s" font-family="%s">'
        '<style>@keyframes blink{0%%,60%%{opacity:1}61%%,100%%{opacity:.25}}@media (prefers-reduced-motion:reduce){*{animation:none!important}}</style>'
        '<rect x="0.5" y="0.5" width="%d" height="%d" rx="3" fill="%s" stroke="%s"/>'
        '<path d="M0.7 11V3.5a2.8 2.8 0 0 1 2.8-2.8H14" fill="none" stroke="%s" stroke-width="1.4"/>'
        '<rect x="11" y="%s" width="5" height="5" fill="%s" style="animation:blink 4s steps(1) infinite"/>'
        '<text x="24" y="18" font-size="9" font-weight="700" fill="%s" textLength="%s" lengthAdjust="spacing">%s</text>'
        '<path d="M%s 7V%d" stroke="%s"/>'
        '<text x="%s" y="18" font-size="10" fill="%s" textLength="%s" lengthAdjust="spacing">%s</text></svg>\n'
        % (w, h, w, h, esc(label + ": " + value), MONO, w - 1, h - 1, BG, LINE, AMBER, n(h / 2 - 2.5), AMBER,
           AMBER, n(lw), esc(label), n(div), h - 7, DIM, n(div + 11), INK, n(vw), esc(value)))
    with open(os.path.join(out_dir(), name), "w", encoding="utf-8", newline="\n") as f:
        f.write(svg)
    print("%-26s %6d bytes  %d x %d" % (name, len(svg.encode("utf-8")), w, h))


def badges():
    badge("badge-runs-on.svg", "RUNS ON", "WINDOWS · LINUX · STEAM DECK · ANDROID · iOS · macOS")
    badge("badge-api.svg", "API", "C + C++ WRAPPER")
    badge("badge-base.svg", "BASE", "SDL3 + bgfx")
    badge("badge-licence.svg", "LICENCE", "AGPL-3.0 + COMMERCIAL")


# --------------------------------------------------------------------------------------------------- social preview

def social():
    """The picture GitHub shows where the repository is linked: 1280 x 640, set by hand in Settings > Social preview.
    GitHub wants a PNG; make one from this file with a browser, for example
    msedge --headless --window-size=1280,640 --screenshot=social-preview.png social-preview.svg"""
    w, h, m, s = 1280, 640, 36, 34
    b = ['<rect width="%d" height="%d" fill="%s"/><rect width="%d" height="%d" fill="url(#grid)"/>' % (w, h, BG, w, h)]
    b.append(line("".join("M%d %dh%dM%d %dv%d" % (cx, cy, dx * s, cx, cy, dy * s)
                          for cx, cy, dx, dy in ((m, m, 1, 1), (w - m, m, -1, 1), (m, h - m, 1, -1), (w - m, h - m, -1, -1))), AMBER, 3))
    lw, ly = 560, 92
    lx = (w - lw) / 2
    runs, lh = logo_runs(lx, ly, lw, every=3)
    b.append('<path d="%s" fill="%s"/>' % (runs, INK))
    b.append('<clipPath id="wm"><path d="%s"/></clipPath><g clip-path="url(#wm)"><rect x="%s" y="%s" width="%d" height="38" fill="%s"/></g>'
             % (runs, n(lx), n(ly + lh * 0.34), lw, AMBER))
    b.append(mono(w / 2 + 10, ly + lh + 48, "RUNTIME", 22, AMBER, "middle", weight=700, ls=20))
    y = ly + lh + 96
    b.append(dm("EVERY GAME IS BECOMING NATIVE SOFTWARE.", w / 2, y, 4.4, anchor="middle"))
    b.append(dm("NUE IS THE RUNTIME UNDERNEATH.", w / 2, y + 54, 4.4, fill=AMBER, anchor="middle"))
    y2 = h - 92
    b.append(line("M96 %dH%d" % (y2 - 36, w - 96), DIM, 1.5, extra='stroke-dasharray="3 8"'))
    b.append(mono(96, y2, "ANY CONSOLE IN", 15, AMBER, weight=700, ls=3))
    b.append(mono(330, y2, "XBOX · PLAYSTATION · NINTENDO · SEGA · WINDOWS", 17, INK, ls=1.5))
    b.append(mono(96, y2 + 36, "EVERY DEVICE OUT", 15, AMBER, weight=700, ls=3))
    b.append(mono(330, y2 + 36, "WINDOWS · LINUX · STEAM DECK · ANDROID · iOS · macOS", 17, INK, ls=1.5))
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" width="%d" height="%d" role="img" aria-label="%s" font-family="%s">'
           '<defs><pattern id="grid" width="32" height="32" patternUnits="userSpaceOnUse"><rect width="2" height="2" fill="#211f1b"/></pattern></defs>'
           % (w, h, w, h, "NUE Engine: every game is becoming native software, NUE is the runtime underneath", MONO)) + "".join(b) + "</svg>\n"
    with open(os.path.join(OUT, "social-preview.svg"), "w", encoding="utf-8", newline="\n") as f:
        f.write(svg)
    print("%-26s %6d bytes" % ("social-preview.svg", len(svg.encode("utf-8"))))


def build(lang=None):
    global LANG, STR
    LANG = lang
    STR = json.load(open(os.path.join(HERE, "i18n", lang + ".json"), encoding="utf-8")) if lang else {}
    print("--", lang or "en")
    hero(); badges(); pipeline(); legacy_layers(); platforms(); stack(); upscaling(); flow(); reverse_engineering()
    if not lang: social()


if __name__ == "__main__":
    build()
    if "--keys" in sys.argv:
        os.makedirs(os.path.join(HERE, "i18n"), exist_ok=True)
        with open(os.path.join(HERE, "i18n", "keys.json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(USED, f, ensure_ascii=False, indent=0)
        print(len(USED), "strings in i18n/keys.json")
    else:
        for name in sorted(os.listdir(os.path.join(HERE, "i18n")) if os.path.isdir(os.path.join(HERE, "i18n")) else []):
            if name.endswith(".json") and name != "keys.json": build(name[:-5])
