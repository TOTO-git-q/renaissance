"""Draws docs/singularity-en.svg and docs/singularity-zh.svg in a pastel pixel-desktop style.

Numbers come from ../bench/results.json. Pixel text uses PixelMplus12 (M+ FONT LICENSE, see FONT-LICENSE.txt),
subset to the glyphs in use and embedded, so GitHub renders it without fetching anything.

    python make_diagram.py [path/to/PixelMplus12-Regular.(ttf|woff2)] [path/to/PixelMplus12-Bold.(ttf|woff2)]
"""
import base64, io, json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
R = json.load(open(os.path.join(HERE, "..", "bench", "results.json"), encoding="utf-8"))
STOCK, EXO = R["stock"], R["game"][1]
FRAME_MS = 1000 / 60

INK, TEXT, MUTED = "#4d23cf", "#2a1f5e", "#6f6290"
DESK, CLOUD, TITLE, BODY, DIALOG, PAPER, RAIL = "#f9e3ff", "#fff6ff", "#f0d1f1", "#fff8ff", "#fdf1ff", "#ffffff", "#f7e1fb"
BEV_HI, BEV_LO, BEV_DARK, INACTIVE = "#fdf2fe", "#815cdd", "#160a3c", "#e3e3e3"
CYAN, ORCHID, PINK, ICE, MARK = "#90f4e4", "#eaa0e8", "#ff7fc4", "#cdecfd", "#fffb83"
BLUE, TRACK, DANGER = "#5bb4e2", "#ddbfee", "#e75252"
SHADOW = "rgba(77,35,207,.5)"
FONT = "PixelM, 'Microsoft YaHei UI', 'Microsoft YaHei', 'PingFang SC', 'Noto Sans CJK SC', sans-serif"

T = {
    "en": dict(
        head="Two roads from a Unity 2018 game to a portrait screen",
        sub="same game · same GPU · same 4K 60 Hz monitor · every number is a PresentMon 2.6 measurement",
        w1="stock.exe", w1_tag="every frame detours through the desktop compositor",
        game=("Unity 2018 game", "D3D11", "draws 2160×3840"),
        blt=("BitBlt swap chain", "SWAP_EFFECT_DISCARD", "what Unity 2018 creates"),
        dwm=("DWM compositor", "GDI copy of every frame", "rotate 270°, desktop clock"),
        mon1=("Windows: portrait", "DWM rotates"),
        meter="present → screen",
        m1=(f"{STOCK['p50']:.2f} ms", f"median · {STOCK['p50'] / FRAME_MS:.1f} frames behind your hands",
            f"Composed: Copy with GPU GDI · {STOCK['frames']:,} frames, {STOCK['minutes'] / 60:.1f} h of real play"),
        w2="exoskeleton.exe", w2_tag="the monitor scans the game's frame out directly",
        game2=("Unity 2018 game", "unchanged", "draws 2160×3840"),
        dll=("dxgi.dll", "next to the game exe", "takes over CreateSwapChain"),
        rot=("rotate", "one HLSL draw", "90° or 270°"),
        portal=("portal", "3840×2160 FLIP_DISCARD", "SCALING_NONE, topmost"),
        mon2=("Windows: landscape", "our shader rotates"),
        vblank=("present", "on vblank"),
        steps=["after 90 frames, arm the watchdog",
               "switch the monitor to its native landscape scan-out",
               "cover it with a borderless portal, rotate each frame in",
               "present in step with the panel's own vblank"],
        wd=("singularity_watchdog.exe", "armed before the switch.", "if the game exits or is killed,", "it turns the monitor back to portrait."),
        m2=(f"{EXO['p50']:.2f} ms", f"median · 0 of {EXO['frames']:,} frames dropped",
            "Hardware: Independent Flip · measured on v4.1, singularity_tearing=1 (v5.3 defaults to vsync, see README)"),
        tray="60Hz  v5.3",
    ),
    "zh": dict(
        head="Unity 2018 游戏到竖屏的两条路",
        sub="同一个游戏 · 同一块显卡 · 同一台 4K 60 Hz 显示器 · 每个数字都是 PresentMon 2.6 实测",
        w1="stock.exe", w1_tag="原版：每一帧都要绕道桌面合成器",
        game=("Unity 2018 游戏", "D3D11", "画 2160×3840"),
        blt=("BitBlt 交换链", "SWAP_EFFECT_DISCARD", "Unity 2018 默认就是它"),
        dwm=("DWM 桌面合成器", "每帧经 GDI 拷贝一遍", "转 270°，再等桌面节拍"),
        mon1=("Windows：竖屏", "DWM 来转"),
        meter="提交 → 上屏",
        m1=(f"{STOCK['p50']:.2f} ms", f"中位延迟 · 比你的手慢 {STOCK['p50'] / FRAME_MS:.1f} 帧",
            f"Composed: Copy with GPU GDI · {STOCK['frames']:,} 帧，{STOCK['minutes'] / 60:.1f} 小时真实游玩"),
        w2="exoskeleton.exe", w2_tag="EXOSKELETON：显示器直接扫描出游戏那一帧",
        game2=("Unity 2018 游戏", "不改一个字节", "照样画 2160×3840"),
        dll=("dxgi.dll", "放在游戏 exe 旁边", "接管 CreateSwapChain"),
        rot=("旋转", "一次 HLSL 绘制", "转 90° 或 270°"),
        portal=("传送门", "3840×2160 FLIP_DISCARD", "SCALING_NONE，置顶"),
        mon2=("Windows：横屏", "我们的着色器来转"),
        vblank=("对准", "vblank"),
        steps=["开局 90 帧后，先挂好看门狗",
               "把显示器切回原生横向扫描",
               "盖上无边框传送门窗口，每帧转好放进去",
               "对准显示器自己的 vblank 提交"],
        wd=("singularity_watchdog.exe", "切换之前就挂好。", "游戏退出或被强杀时，", "由它把显示器转回竖屏。"),
        m2=(f"{EXO['p50']:.2f} ms", f"中位延迟 · {EXO['frames']:,} 帧丢 0 帧",
            "Hardware: Independent Flip · v4.1 撕裂提交模式实测（singularity_tearing=1）；v5.3 默认垂直同步，见 README"),
        tray="60Hz  v5.3",
    ),
}

# 12x12 pixel sprites, drawn for this diagram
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
        s = s.replace("&", "&amp;").replace("<", "&lt;")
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


def text_w(s, size):
    return sum(size * (0.5 if ord(c) < 0x2E80 else 1.0) for c in s)


def bevel(d, x, y, w, h, fill=RAIL, hi=BEV_HI, lo=BEV_LO):
    d.rect(x, y, w, h, fill)
    d.add(f'<path d="M{x:g},{y + h:g}V{y:g}H{x + w:g}" fill="none" stroke="{hi}" stroke-width="2"/>')
    d.add(f'<path d="M{x + w:g},{y:g}V{y + h:g}H{x:g}" fill="none" stroke="{lo}" stroke-width="2"/>')


def window(d, x, y, w, h, title, tag, active):
    if active:
        d.rect(x + 4, y + 4, w, h, SHADOW)
    d.rect(x, y, w, h, CYAN if active else INACTIVE, INK)
    d.rect(x + 5, y + 5, w - 10, 30, TITLE if active else INACTIVE, INK)
    d.sprite("heart", x + 14, y + 14, 1.5, PINK if active else MUTED)
    d.text(x + 34, y + 26, title, 16, INK, 700)
    d.text(x + 46 + text_w(title, 16), y + 25, tag, 12, MUTED)
    bx = x + w - 5 - 4 - 20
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


def card(d, x, y, w, h, icon, lines, kind="plain"):
    if kind == "primary":
        bevel(d, x, y, w, h, INK, PAPER, BEV_DARK)
        c_title, c_body, c_icon = PAPER, "#e6dcff", MARK
    elif kind == "danger":
        bevel(d, x, y, w, h, "#fde8f0", BEV_HI, DANGER)
        d.rect(x - 2, y - 2, w + 4, h + 4, "none", DANGER, 2)
        c_title, c_body, c_icon = DANGER, TEXT, DANGER
    else:
        bevel(d, x, y, w, h)
        c_title, c_body, c_icon = INK, TEXT, INK
    d.sprite(icon, x + 12, y + 12, 2, c_icon)
    d.text(x + 42, y + 30, lines[0], 16, c_title, 700)
    for i, s in enumerate(lines[1:]):
        d.text(x + 14, y + 62 + i * 22, s, 12, c_body)
    if kind == "danger":
        d.rect(x + w - 28, y - 12, 22, 22, MARK, INK)
        d.text(x + w - 17, y + 5, "!", 16, INK, 700, "middle")


def arrow(d, x1, x2, y, labels=()):
    d.rect(x1, y - 2, x2 - x1 - 8, 4, INK)
    for dx, hh in ((0, 14), (2, 10), (4, 6), (6, 2)):
        d.rect(x2 - 8 + dx, y - hh / 2, 2, hh, INK)
    for i, s in enumerate(labels):
        d.text((x1 + x2) / 2, y + 22 + i * 16, s, 12, MUTED, anchor="middle")


def monitor(d, x, y, accent, caption):
    d.rect(x + 4, y + 4, 70, 118, SHADOW)
    d.rect(x, y, 70, 118, PAPER, INK)
    d.rect(x + 6, y + 6, 58, 106, accent)
    for i in range(6):
        d.rect(x + 12, y + 16 + i * 15, 46, 3, PAPER, extra=' fill-opacity=".8"')
    d.rect(x + 28, y + 118, 14, 10, INK)
    d.rect(x + 14, y + 128, 42, 5, INK)
    d.text(x + 35, y + 154, caption[0], 12, INK, 700, "middle")
    d.text(x + 35, y + 172, caption[1], 12, MUTED, anchor="middle")


def meter(d, x, y, label, ms, color, lines):
    d.text(x, y + 15, label, 12, MUTED)
    bx = x + 118
    for i in range(25):  # 25 blocks x 2 ms = 0..50 ms
        d.rect(bx + i * 14, y + 2, 11, 16, TRACK)
        fill = min(max((ms - i * 2) / 2, 0), 1)
        if fill > 0:
            d.rect(bx + i * 14, y + 2, max(11 * fill, 3), 16, color)
    tx = bx + 25 * 14 + 14
    d.text(tx, y + 19, lines[0], 24, DANGER if color == DANGER else INK, 700)
    d.text(tx + text_w(lines[0], 24) + 14, y + 17, lines[1], 12, TEXT)
    d.text(x, y + 46, lines[2], 12, MUTED)


def desktop(d):
    d.rect(0, 0, d.w, d.h, DESK)
    for cx, cy, s in ((820, 14, 6), (1000, 92, 4), (560, 418, 4), (20, 880, 4), (880, 900, 3)):
        for dx, dy, w, h in ((3, 0, 8, 2), (1, 2, 13, 2), (0, 4, 18, 2), (4, 6, 9, 1)):
            d.rect(cx + dx * s, cy + dy * s, w * s, h * s, CLOUD)
    for sx, sy in ((1150, 40), (700, 104), (1180, 430), (20, 440), (640, 914)):
        d.rect(sx, sy - 6, 2, 14, PAPER)
        d.rect(sx - 6, sy, 14, 2, PAPER)


def taskbar(d, t):
    y = d.h - 40
    d.rect(0, y, d.w, 40, RAIL)
    d.rect(0, y, d.w, 2, INK)
    bevel(d, 8, y + 7, 92, 27)
    d.sprite("heart", 20, y + 15, 1.5, PINK)
    d.text(40, y + 26, "start", 12, INK, 700)
    bevel(d, 110, y + 7, 150, 27)
    d.text(122, y + 26, t["w1"], 12, MUTED)
    bevel(d, 268, y + 7, 170, 27, PAPER, BEV_LO, BEV_HI)
    d.text(280, y + 26, t["w2"], 12, INK, 700)
    bevel(d, d.w - 128, y + 7, 120, 27, RAIL, BEV_LO, BEV_HI)
    d.text(d.w - 68, y + 26, t["tray"], 12, INK, anchor="middle")


def font_face(regular, bold, used):
    if not regular:
        return ""
    from fontTools import subset
    from fontTools.ttLib import TTFont
    css = []
    for path, weight in ((regular, 400), (bold, 700)):
        if not path:
            continue
        f = TTFont(path)
        cmap = f.getBestCmap()
        keep = sorted({ord(c) for c in used if ord(c) < 0x2E80 and ord(c) in cmap})
        opts = subset.Options()
        opts.flavor = "woff2"
        opts.layout_features = []
        opts.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14]
        sub = subset.Subsetter(opts)
        sub.populate(unicodes=keep)
        sub.subset(f)
        buf = io.BytesIO()
        f.flavor = "woff2"
        f.save(buf)
        b64 = base64.b64encode(buf.getvalue()).decode()
        css.append(f"@font-face{{font-family:PixelM;font-weight:{weight};src:url(data:font/woff2;base64,{b64}) format('woff2')}}")
    return "<style>" + "".join(css) + "</style>"


def draw(lang, regular, bold):
    t = T[lang]
    d = Doc(1200, 960)
    desktop(d)
    d.text(43, 59, t["head"], 28, ORCHID, 700)
    d.text(40, 56, t["head"], 28, INK, 700)
    d.rect(40, 70, text_w(t["sub"], 12) + 16, 22, MARK)
    d.text(48, 86, t["sub"], 12, TEXT)

    # window 1: stock, inactive, behind
    x, y, w, h = window(d, 30, 108, 1090, 318, t["w1"], t["w1_tag"], active=False)
    card(d, x + 22, y + 24, 206, 124, "note", t["game"])
    arrow(d, x + 236, x + 276, y + 86)
    card(d, x + 284, y + 24, 232, 124, "chain", t["blt"])
    arrow(d, x + 524, x + 564, y + 86)
    card(d, x + 572, y + 24, 252, 124, "stack", t["dwm"], "danger")
    arrow(d, x + 832, x + 944, y + 86)
    monitor(d, x + 958, y + 14, "#f6c3d3", t["mon1"])
    meter(d, x + 22, y + 196, t["meter"], STOCK["p50"], DANGER, t["m1"])

    # window 2: exoskeleton, active, in front
    x, y, w, h = window(d, 70, 452, 1100, 446, t["w2"], t["w2_tag"], active=True)
    card(d, x + 18, y + 24, 178, 124, "note", t["game2"])
    arrow(d, x + 202, x + 232, y + 86)
    card(d, x + 238, y + 24, 218, 124, "gear", t["dll"], "primary")
    arrow(d, x + 462, x + 492, y + 86)
    card(d, x + 498, y + 24, 160, 124, "spin", t["rot"])
    arrow(d, x + 664, x + 694, y + 86)
    card(d, x + 700, y + 24, 230, 124, "star", t["portal"])
    arrow(d, x + 936, x + 984, y + 86, t["vblank"])
    monitor(d, x + 990, y + 14, ICE, t["mon2"])
    for i, s in enumerate(t["steps"]):
        sy = y + 176 + i * 30
        bevel(d, x + 18, sy, 22, 22, INK, PAPER, BEV_DARK)
        d.text(x + 29, sy + 16, str(i + 1), 12, PAPER, 700, "middle")
        d.text(x + 52, sy + 16, s, 12, TEXT)
    wx, wy = x + 560, y + 196
    d.add(f'<path d="M{wx + 334:g},{wy + 46:g}H{x + 1025:g}V{y + 196:g}" fill="none" stroke="{INK}" stroke-width="2" stroke-dasharray="6 4"/>')
    for dy, ww in ((0, 2), (2, 6), (4, 10), (6, 14)):
        d.rect(x + 1025 + 1 - ww / 2, y + 190 + dy, ww, 2, INK)
    d.rect(wx + 4, wy + 4, 334, 104, SHADOW)
    d.rect(wx, wy, 334, 104, CYAN, INK)
    d.rect(wx + 4, wy + 4, 326, 24, TITLE, INK)
    d.sprite("heart", wx + 11, wy + 11, 1, PINK)
    d.text(wx + 26, wy + 21, t["wd"][0], 12, INK, 700)
    d.rect(wx + 4, wy + 31, 326, 69, DIALOG, INK)
    d.sprite("dog", wx + 14, wy + 42, 3, INK)
    for i, s in enumerate(t["wd"][1:]):
        d.text(wx + 62, wy + 50 + i * 19, s, 12, TEXT)
    meter(d, x + 18, y + 318, t["meter"], EXO["p50"], BLUE, t["m2"])

    taskbar(d, t)
    head = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{d.w}" height="{d.h}" viewBox="0 0 {d.w} {d.h}" '
            f'font-family="{FONT}">')
    svg = head + font_face(regular, bold, d.used) + "\n" + "\n".join(d.o) + "\n</svg>\n"
    with open(os.path.join(HERE, f"singularity-{lang}.svg"), "w", encoding="utf-8", newline="\n") as fh:
        fh.write(svg)
    return len(svg)


if __name__ == "__main__":
    reg = sys.argv[1] if len(sys.argv) > 1 else None
    bold = sys.argv[2] if len(sys.argv) > 2 else None
    for lang in T:
        print(lang, draw(lang, reg, bold), "bytes")
