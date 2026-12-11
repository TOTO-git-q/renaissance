"""Pastel pixel-desktop drawing kit shared by the diagram scripts in this folder.

Palette and chrome follow the Windose look (cyan bezel, 2 px purple frames, lavender titlebars,
hard purple shadows). Latin text is PixelMplus12, measured from the font itself and embedded as a subset.
"""
import base64, io, os, re

HERE = os.path.dirname(os.path.abspath(__file__))
FONT_DIR = os.path.join(HERE, "fonts")
FONT_FILES = {400: "PixelMplus12-Regular.woff2", 700: "PixelMplus12-Bold.woff2"}

INK, TEXT, MUTED = "#4d23cf", "#2a1f5e", "#6f6290"
DESK, CLOUD, TITLE, BODY, DIALOG, PAPER, RAIL = "#f9e3ff", "#fff6ff", "#f0d1f1", "#fff8ff", "#fdf1ff", "#ffffff", "#f7e1fb"
BEV_HI, BEV_LO, BEV_DARK, INACTIVE = "#fdf2fe", "#815cdd", "#160a3c", "#e3e3e3"
CYAN, ORCHID, PINK, ICE, MARK = "#90f4e4", "#eaa0e8", "#ff7fc4", "#cdecfd", "#fffb83"
BLUE, TRACK, DANGER, OK, PANEL = "#5bb4e2", "#ddbfee", "#e75252", "#48b75d", "#efe6ff"
ROSE = "#fde8f0"
SHADOW = "rgba(77,35,207,.5)"
FONT = "PixelM, 'Microsoft YaHei UI', 'Microsoft YaHei', 'PingFang SC', 'Noto Sans CJK SC', sans-serif"

_ADV = None


def _advances():
    global _ADV
    if _ADV is None:
        from fontTools.ttLib import TTFont
        f = TTFont(os.path.join(FONT_DIR, FONT_FILES[400]))
        cmap, hm, upm = f.getBestCmap(), f["hmtx"], f["head"].unitsPerEm
        _ADV = {cp: hm[g][0] / upm for cp, g in cmap.items()}
    return _ADV


def text_w(s, size):
    adv = _advances()
    return sum(size * adv.get(ord(c), 1.0) for c in s)


NO_LINE_START = set("，。、；：！？）」』】》〉”’…")


def wrap(s, size, maxw):
    tokens = re.findall(r"[⺀-￿]|[^\s⺀-￿]+\s*|\s+", s)
    lines, cur = [], ""
    for t in tokens:
        if t in NO_LINE_START and cur.strip():  # CJK closing punctuation hangs on the line above
            cur += t
            continue
        if cur.strip() and text_w((cur + t).rstrip(), size) > maxw:
            lines.append(cur.rstrip())
            cur = t.lstrip()
        else:
            cur += t
    if cur.strip():
        lines.append(cur.rstrip())
    return lines


# 12x12 pixel sprites, drawn for these diagrams
SPRITES = {
    "note": ["....XXXXXXX.", "....XXXXXXX.", "....X.....X.", "....X.....X.", "....X.....X.", "....X.....X.",
             "....X.....X.", ".XXXX..XXXX.", "XXXXX.XXXXX.", "XXXXX.XXXXX.", ".XXX...XXX..", "............"],
    "chain": ["XXXXXXXXXX..", "X........X..", "X.XXXXXX.X..", "X........X..", "X.XXXX...X..", "X........XXX",
              "XXXXXXXXXX.X", "..X........X", "..X.XXXXX..X", "..X........X", "..XXXXXXXXXX", "............"],
    "stack": ["XXXXXXXX....", "X......X....", "X..XXXXXXXX.", "X..X......X.", "XXXX......X.", "...X......X.",
              "...X..XXXXXXX", "...XXXX.....X", "......X.....X", "......X.....X", "......XXXXXXX", "............"],
    "gear": ["....X..X....", "..XXXXXXXX..", ".XXXXXXXXXX.", ".XXX....XXX.", "XXX......XXX", ".XX......XX.",
             ".XX......XX.", "XXX......XXX", ".XXX....XXX.", ".XXXXXXXXXX.", "..XXXXXXXX..", "....X..X...."],
    "spin": ["...XXXXX....", "..X.....X...", ".X.......X..", "X.......XXXX", "X........XX.", "X.........X.",
             ".X..........", ".X.......X..", "..X.....X...", "...XXXXX....", "............", "............"],
    "star": [".....X......", ".....X......", "....XXX.....", "XXXXXXXXXXX.", ".XXXXXXXXX..", "..XXXXXXX...",
             "..XXX.XXX...", ".XX.....XX..", ".X.......X..", "............", "............", "............"],
    "dog": ["X........X..", "XX......XX..", "XXXXXXXXXX..", "XX.XXXX.XX..", "XX.XXXX.XX..", "XXXXXXXXXX..",
            ".XXXX..XXXX.", ".XXXXXXXXXX.", "..XX....XX..", "...XXXXXX...", "............", "............"],
    "heart": [".XX...XX....", "XXXX.XXXX...", "XXXXXXXXX...", "XXXXXXXXX...", ".XXXXXXX....", "..XXXXX.....",
              "...XXX......", "....X.......", "............", "............", "............", "............"],
    "ask": ["...XXXXX....", "..XX...XX...", "..XX...XX...", ".......XX...", "......XX....", ".....XX.....",
            ".....XX.....", "............", ".....XX.....", ".....XX.....", "............", "............"],
    "speaker": ["......X.....", ".....XX..X..", "....XXX...X.", "XXXXXXX.X..X", "XXXXXXX..X.X", "XXXXXXX..X.X",
                "XXXXXXX.X..X", "....XXX...X.", ".....XX..X..", "......X.....", "............", "............"],
    "window": ["XXXXXXXXXXXX", "X.X.X......X", "XXXXXXXXXXXX", "X..........X", "X..........X", "X..........X",
               "X..........X", "X..........X", "X..........X", "XXXXXXXXXXXX", "............", "............"],
    "folder": ["XXXX........", "X..XXXXXXXX.", "X.........X.", "XXXXXXXXXXX.", "X.........X.", "X.........X.",
               "X.........X.", "X.........X.", "XXXXXXXXXXX.", "............", "............", "............"],
    "check": ["..........XX", ".........XX.", "........XX..", "XX.....XX...", ".XX...XX....", "..XX.XX.....",
              "...XXX......", "....X.......", "............", "............", "............", "............"],
}


class Doc:
    def __init__(self, w, h):
        self.w, self.h, self.o, self.used = w, h, [], set()

    def add(self, s):
        self.o.append(s)

    def rect(self, x, y, w, h, fill, stroke=None, sw=2, extra=""):
        s = f' stroke="{stroke}" stroke-width="{sw}"' if stroke else ""
        self.add(f'<rect x="{x:g}" y="{y:g}" width="{w:g}" height="{h:g}" fill="{fill}"{s}{extra}/>')

    def text(self, x, y, s, size=12, fill=TEXT, weight=400, anchor="start"):
        self.used.update(s)
        s = s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
        a = f' text-anchor="{anchor}"' if anchor != "start" else ""
        b = ' font-weight="700"' if weight == 700 else ""
        self.add(f'<text x="{x:g}" y="{y:g}" font-size="{size}"{b}{a} fill="{fill}">{s}</text>')

    def sprite(self, name, x, y, px, color):
        d = []
        for j, row in enumerate(SPRITES[name]):
            for i, c in enumerate(row):
                if c == "X":
                    d.append(f"M{x + i * px:g},{y + j * px:g}h{px:g}v{px:g}h-{px:g}z")
        self.add(f'<path d="{"".join(d)}" fill="{color}"/>')

    def save(self, path):
        head = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w}" height="{self.h}" '
                f'viewBox="0 0 {self.w} {self.h}" font-family="{FONT}">')
        svg = head + font_face(self.used) + "\n" + "\n".join(self.o) + "\n</svg>\n"
        with open(path, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(svg)
        return len(svg)


def font_face(used):
    from fontTools import subset
    from fontTools.ttLib import TTFont
    css = []
    for weight, name in FONT_FILES.items():
        f = TTFont(os.path.join(FONT_DIR, name))
        cmap = f.getBestCmap()
        keep = sorted({ord(c) for c in used if ord(c) in cmap and ord(c) < 0x2E80} | {0x20})
        opts = subset.Options()
        opts.flavor = "woff2"
        opts.layout_features = []
        opts.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14]
        opts.drop_tables += ["FFTM"]
        sub = subset.Subsetter(opts)
        sub.populate(unicodes=keep)
        sub.subset(f)
        buf = io.BytesIO()
        f.flavor = "woff2"
        f.save(buf)
        b64 = base64.b64encode(buf.getvalue()).decode()
        css.append(f"@font-face{{font-family:PixelM;font-weight:{weight};src:url(data:font/woff2;base64,{b64}) format('woff2')}}")
    return "<style>" + "".join(css) + "</style>"


# ---- chrome --------------------------------------------------------------------------------------

def bevel(d, x, y, w, h, fill=RAIL, hi=BEV_HI, lo=BEV_LO):
    d.rect(x, y, w, h, fill)
    d.add(f'<path d="M{x:g},{y + h:g}V{y:g}H{x + w:g}" fill="none" stroke="{hi}" stroke-width="2"/>')
    d.add(f'<path d="M{x + w:g},{y:g}V{y + h:g}H{x:g}" fill="none" stroke="{lo}" stroke-width="2"/>')


def window(d, x, y, w, h, title, tag="", active=True, icon="heart", title_size=16):
    """Draws a Windose window; returns the body rect (x, y, w, h)."""
    if active:
        d.rect(x + 4, y + 4, w, h, SHADOW)
    d.rect(x, y, w, h, CYAN if active else INACTIVE, INK)
    d.rect(x + 5, y + 5, w - 10, 30, TITLE if active else INACTIVE, INK)
    d.sprite(icon, x + 14, y + 14, 1.5, PINK if active else MUTED)
    d.text(x + 34, y + 26, title, title_size, INK, 700)
    tag_x = x + 46 + text_w(title, title_size)
    if tag and tag_x + text_w(tag, 12) <= x + w - 9 - 3 * 23 - 8:  # only when it clears the buttons
        d.text(tag_x, y + 25, tag, 12, MUTED)
    bx = x + w - 9 - 20
    for kind in ("close", "max", "min"):
        d.rect(bx, y + 10, 20, 20, "none", INK)
        if kind == "close":
            d.add(f'<path d="M{bx + 5:g},{y + 15:g}l10,10M{bx + 15:g},{y + 15:g}l-10,10" stroke="{INK}" stroke-width="2"/>')
        elif kind == "max":
            d.rect(bx + 5, y + 15, 10, 10, "none", INK)
        else:
            d.rect(bx + 5, y + 22, 10, 2, INK)
        bx -= 23
    d.rect(x + 5, y + 39, w - 10, h - 39 - 17, BODY, INK)
    d.rect(x + 6, y + h - 11, 61, 7, ORCHID)
    d.rect(x + 70, y + h - 11, 7, 7, PINK)
    return x + 5, y + 39, w - 10, h - 39 - 17


WIN_CHROME = 39 + 17  # vertical space taken by titlebar + footer


def mini_window(d, x, y, w, h, title, fill=DIALOG):
    d.rect(x + 4, y + 4, w, h, SHADOW)
    d.rect(x, y, w, h, CYAN, INK)
    d.rect(x + 4, y + 4, w - 8, 24, TITLE, INK)
    d.sprite("heart", x + 11, y + 11, 1, PINK)
    d.text(x + 26, y + 21, title, 12, INK, 700)
    d.rect(x + 4, y + 31, w - 8, h - 35, fill, INK)
    return x + 4, y + 31, w - 8, h - 35


def sticker(d, x, y, label="v5.3"):
    w = text_w(label, 12) + 10
    d.rect(x + 2, y + 2, w, 18, SHADOW)
    d.rect(x, y, w, 18, MARK, INK)
    d.text(x + 5, y + 14, label, 12, INK, 700)
    return w


def badge(d, x, y, label, size=22):
    bevel(d, x, y, size, size, INK, PAPER, BEV_DARK)
    d.text(x + size / 2, y + size / 2 + 6, label, 12, PAPER, 700, "middle")


def arrow_r(d, x1, x2, y, color=INK, labels=(), label_color=MUTED):
    d.rect(x1, y - 2, x2 - x1 - 8, 4, color)
    for dx, hh in ((0, 14), (2, 10), (4, 6), (6, 2)):
        d.rect(x2 - 8 + dx, y - hh / 2, 2, hh, color)
    for i, s in enumerate(labels):
        d.text((x1 + x2) / 2, y + 22 + i * 16, s, 12, label_color, anchor="middle")


def arrow_d(d, x, y1, y2, color=INK):
    d.rect(x - 2, y1, 4, y2 - y1 - 8, color)
    for dy, ww in ((0, 14), (2, 10), (4, 6), (6, 2)):
        d.rect(x - ww / 2, y2 - 8 + dy, ww, 2, color)


def arrow_path(d, pts, color=INK, dashed=False):
    """Orthogonal polyline ending in a pixel arrowhead."""
    dash = ' stroke-dasharray="6 4"' if dashed else ""
    p = "M" + " L".join(f"{x:g},{y:g}" for x, y in pts[:-1])
    (ax, ay), (bx, by) = pts[-2], pts[-1]
    if bx > ax:
        tip = (bx - 8, by)
    elif bx < ax:
        tip = (bx + 8, by)
    elif by > ay:
        tip = (bx, by - 8)
    else:
        tip = (bx, by + 8)
    p += f" L{tip[0]:g},{tip[1]:g}"
    d.add(f'<path d="{p}" fill="none" stroke="{color}" stroke-width="{2 if dashed else 4}"{dash}/>')
    for k, hh in enumerate((14, 10, 6, 2)):
        o = k * 2
        if bx > ax:
            d.rect(bx - 8 + o, by - hh / 2, 2, hh, color)
        elif bx < ax:
            d.rect(bx + 6 - o, by - hh / 2, 2, hh, color)
        elif by > ay:
            d.rect(bx - hh / 2, by - 8 + o, hh, 2, color)
        else:
            d.rect(bx - hh / 2, by + 6 - o, hh, 2, color)


def desktop(d, clouds=None, sparkles=None):
    d.rect(0, 0, d.w, d.h, DESK)
    for cx, cy, s in clouds or ():
        for dx, dy, w, h in ((3, 0, 8, 2), (1, 2, 13, 2), (0, 4, 18, 2), (4, 6, 9, 1)):
            d.rect(cx + dx * s, cy + dy * s, w * s, h * s, CLOUD)
    for sx, sy in sparkles or ():
        d.rect(sx, sy - 6, 2, 14, PAPER)
        d.rect(sx - 6, sy, 14, 2, PAPER)


def title_block(d, head, sub, x=40, y=56):
    d.text(x + 3, y + 3, head, 28, ORCHID, 700)
    d.text(x, y, head, 28, INK, 700)
    d.rect(x, y + 14, text_w(sub, 12) + 16, 22, MARK)
    d.text(x + 8, y + 30, sub, 12, TEXT)


# The afdian QR exactly as afdian generates it for this item (decoded from assets/afdian.png).
AFDIAN_QR = "https://afdian.com/item/4e6314aef53e11f1bcc3525400c8052f?utm_source=qrpic&utm_medium=link"
QR_PX = 4


def _qr_matrix(data=AFDIAN_QR):
    import qrcode  # build-time only: pip install qrcode
    q = qrcode.QRCode(error_correction=qrcode.constants.ERROR_CORRECT_M, border=0)
    q.add_data(data)
    q.make(fit=True)
    return q.get_matrix()


def qr_window(d, x, y, title, caption, measure=False):
    """A small Windose dialog holding the afdian QR, drawn module by module so it stays crisp."""
    m = _qr_matrix()
    side = len(m) * QR_PX + 2 * 4 * QR_PX          # 4-module quiet zone
    w = side + 8 + 16
    cap = wrap(caption, 12, w - 24)
    h = 31 + 8 + side + 6 + len(cap) * 17 + 10
    if measure:
        return w, h
    bx, by, bw, bh = mini_window(d, x, y, w, h, title)
    qx, qy = bx + 8, by + 8
    d.rect(qx, qy, side, side, PAPER, INK)
    o = qx + 4 * QR_PX
    path = []
    for j, row in enumerate(m):
        i = 0
        while i < len(row):
            if row[i]:
                k = i
                while k < len(row) and row[k]:
                    k += 1
                path.append(f"M{o + i * QR_PX:g},{qy + 4 * QR_PX + j * QR_PX:g}h{(k - i) * QR_PX:g}v{QR_PX:g}h-{(k - i) * QR_PX:g}z")
                i = k
            else:
                i += 1
    d.add(f'<path d="{"".join(path)}" fill="{INK}"/>')
    for i, s in enumerate(cap):
        d.text(bx + bw / 2, qy + side + 18 + i * 17, s, 12, INK, 700, "middle")
    return w, h
