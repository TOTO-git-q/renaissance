"""Draws singularity-en.svg / singularity-zh.svg: the stock path versus the EXOSKELETON path.

Labels only, no narration. Numbers come from ../bench/results.json. Run:  python make_diagram.py
"""
import json, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ngo_kit import (Doc, HERE, INK, TEXT, MUTED, PAPER, ORCHID, PINK, ICE, MARK, BLUE, TRACK, DANGER, ROSE,
                     SHADOW, DIALOG, TITLE, CYAN, BEV_HI, BEV_DARK, text_w, bevel, window, mini_window, sticker,
                     arrow_r, desktop, qr_window)

R = json.load(open(os.path.join(HERE, "..", "bench", "results.json"), encoding="utf-8"))
STOCK = R["stock"]
EXO = next(g for g in R["game"] if g["file"] == "game_singularity_v4.1_tearing.csv")
SPEC = "Unity 2018.4 · D3D11 · 2160×3840 · RTX 5060 Laptop · 4K 60 Hz · PresentMon 2.6"


def n(v):
    return f"{v:,}"


T = {
    "en": dict(
        hero=("presentmon.csv", "present → scan-out, median"),
        rows=[("stock", STOCK, DANGER,
               f"Composed: Copy with GPU GDI · {n(STOCK['frames'])} frames · {STOCK['minutes'] / 60:.1f} h · {n(STOCK['dropped'])} dropped"),
              ("EXOSKELETON", EXO, BLUE,
               f"Hardware: Independent Flip · {n(EXO['frames'])} frames · {n(EXO['dropped'])} dropped · v4.1, tearing=1")],
        w1="stock.exe",
        game=("Unity 2018", "D3D11", "2160×3840"),
        blt=("BitBlt", "SWAP_EFFECT_DISCARD"),
        dwm=("DWM", "GDI copy", "rotate 270°"),
        mon1=("portrait", "270°"),
        w2="exoskeleton.exe",
        dll=("dxgi.dll", "proxy", "CreateSwapChain"),
        rot=("rotate", "HLSL", "90° / 270°"),
        portal=("portal", "FLIP_DISCARD", "SCALING_NONE"),
        mon2=("landscape", "0°"),
        chips=["frame 90", "watchdog", "orientation 0°", "portal", "flip on vblank"],
        wd=("singularity_watchdog.exe", "exit · crash · kill  →  portrait"),
        qr=("主播的铁碗 · afdian", "scan to support on afdian"),
    ),
    "zh": dict(
        hero=("presentmon.csv", "提交 → 上屏，中位数"),
        rows=[("原版", STOCK, DANGER,
               f"Composed: Copy with GPU GDI · {n(STOCK['frames'])} 帧 · {STOCK['minutes'] / 60:.1f} 小时 · 丢 {n(STOCK['dropped'])} 帧"),
              ("EXOSKELETON", EXO, BLUE,
               f"Hardware: Independent Flip · {n(EXO['frames'])} 帧 · 丢 {n(EXO['dropped'])} 帧 · v4.1 tearing=1")],
        w1="stock.exe",
        game=("Unity 2018", "D3D11", "2160×3840"),
        blt=("BitBlt 交换链", "SWAP_EFFECT_DISCARD"),
        dwm=("DWM 合成", "GDI 拷贝", "旋转 270°"),
        mon1=("竖屏", "270°"),
        w2="exoskeleton.exe",
        dll=("dxgi.dll", "代理 DLL", "CreateSwapChain"),
        rot=("旋转", "HLSL", "90° / 270°"),
        portal=("传送门", "FLIP_DISCARD", "SCALING_NONE"),
        mon2=("横屏", "0°"),
        chips=["第 90 帧", "看门狗", "方向 0°", "传送门", "vblank 翻转"],
        wd=("singularity_watchdog.exe", "退出 · 崩溃 · 强杀  →  竖屏"),
        qr=("主播的铁碗", "爱发电扫码投喂"),
    ),
}

CARD_H = 104


def card(d, x, y, w, icon, lines, kind="plain"):
    h = CARD_H
    if kind == "primary":
        bevel(d, x, y, w, h, INK, PAPER, BEV_DARK)
        c_title, c_body, c_icon = PAPER, "#e6dcff", MARK
    elif kind == "danger":
        bevel(d, x, y, w, h, ROSE, BEV_HI, DANGER)
        d.rect(x - 2, y - 2, w + 4, h + 4, "none", DANGER, 2)
        c_title, c_body, c_icon = DANGER, TEXT, DANGER
    else:
        bevel(d, x, y, w, h)
        c_title, c_body, c_icon = INK, TEXT, INK
    d.sprite(icon, x + 12, y + 12, 2, c_icon)
    d.text(x + 42, y + 30, lines[0], 16, c_title, 700)
    for i, s in enumerate(lines[1:]):
        d.text(x + 14, y + 60 + i * 22, s, 12, c_body)
    if kind == "danger":
        d.rect(x + w - 28, y - 12, 22, 22, MARK, INK)
        d.text(x + w - 17, y + 5, "!", 16, INK, 700, "middle")


def monitor(d, x, y, accent, caption, portrait):
    """A small pixel monitor; the panel is drawn tall or wide to show its orientation."""
    w, h = (64, 104) if portrait else (104, 64)
    ox = x + (104 - w) / 2
    d.rect(ox + 4, y + 4, w, h, SHADOW)
    d.rect(ox, y, w, h, PAPER, INK)
    d.rect(ox + 6, y + 6, w - 12, h - 12, accent)
    for i in range((h - 24) // 14):
        d.rect(ox + 12, y + 14 + i * 14, w - 24, 3, PAPER, extra=' fill-opacity=".8"')
    d.rect(x + 45, y + h, 14, 8, INK)
    d.rect(x + 32, y + h + 8, 40, 5, INK)
    d.text(x + 52, y + h + 32, caption[0], 12, INK, 700, "middle")
    d.text(x + 52, y + h + 50, caption[1], 12, MUTED, anchor="middle")


def hero(d, x, y, w, t):
    rows = t["rows"]
    h = 39 + 18 + len(rows) * 64 + 4 + 17
    bx, by, bw, bh = window(d, x, y, w, h, t["hero"][0], t["hero"][1], icon="chain")
    lx, gx = bx + 16, bx + 150
    for k, (label, r, color, note) in enumerate(rows):
        ry = by + 18 + k * 64
        d.text(lx, ry + 18, label, 14, INK, 700)
        for i in range(25):  # 25 blocks x 2 ms = 0..50 ms
            d.rect(gx + i * 14, ry + 4, 11, 18, TRACK)
            fill = min(max((r["p50"] - i * 2) / 2, 0), 1)
            if fill > 0:
                d.rect(gx + i * 14, ry + 4, max(11 * fill, 3), 18, color)
        vx = gx + 25 * 14 + 12
        val = f"{r['p50']:.2f} ms"
        d.text(vx, ry + 22, val, 24, DANGER if color == DANGER else INK, 700)
        d.text(vx + text_w(val, 24) + 16, ry + 20, f"p95 {r['p95']:.2f} · p99 {r['p99']:.2f}", 12, TEXT)
        d.text(gx, ry + 44, note, 12, MUTED)
    return h


def chips(d, x, y, labels):
    cx = x
    for i, s in enumerate(labels):
        w = text_w(s, 12) + 22
        bevel(d, cx, y, w, 26, DIALOG)
        d.text(cx + w / 2, y + 18, s, 12, INK, 700, "middle")
        cx += w
        if i < len(labels) - 1:
            arrow_r(d, cx + 4, cx + 26, y + 13)
            cx += 30
    return cx


def draw(lang):
    t = T[lang]
    W = 1200
    d = Doc(W, 2000)
    body, saved = [], d.o
    d.o = body

    # header: name, version, test rig
    d.text(43, 67, "EXOSKELETON", 32, ORCHID, 700)
    d.text(40, 64, "EXOSKELETON", 32, INK, 700)
    sticker(d, 52 + text_w("EXOSKELETON", 32), 44, "v5.3")
    d.rect(40, 80, text_w(SPEC, 12) + 16, 22, MARK)
    d.text(48, 96, SPEC, 12, TEXT)

    qw, qh = qr_window(d, 0, 0, *t["qr"], measure=True)
    qx = W - 26 - qw
    qr_window(d, qx, 20, *t["qr"])
    hh = hero(d, 30, 120, qx - 30 - 24, t)
    y = max(120 + hh, 20 + qh) + 28

    # stock: inactive, behind
    x, yy, w, h = window(d, 30, y, 1090, 39 + 22 + CARD_H + 56 + 17, t["w1"], active=False)
    cy = yy + 22
    card(d, x + 22, cy, 206, "note", t["game"])
    arrow_r(d, x + 236, x + 276, cy + CARD_H / 2)
    card(d, x + 284, cy, 232, "chain", t["blt"])
    arrow_r(d, x + 524, x + 564, cy + CARD_H / 2)
    card(d, x + 572, cy, 252, "stack", t["dwm"], "danger")
    arrow_r(d, x + 832, x + 934, cy + CARD_H / 2)
    monitor(d, x + 940, cy - 6, "#f6c3d3", t["mon1"], portrait=True)
    y = yy + h + 17 + 26

    # exoskeleton: active, in front
    h2 = 39 + 22 + CARD_H + 64 + 26 + 22 + 17
    x, yy, w, h = window(d, 70, y, 1100, h2, t["w2"], active=True)
    cy = yy + 22
    card(d, x + 18, cy, 178, "note", t["game"])
    arrow_r(d, x + 202, x + 232, cy + CARD_H / 2)
    card(d, x + 238, cy, 218, "gear", t["dll"], "primary")
    arrow_r(d, x + 462, x + 492, cy + CARD_H / 2)
    card(d, x + 498, cy, 160, "spin", t["rot"])
    arrow_r(d, x + 664, x + 694, cy + CARD_H / 2)
    card(d, x + 700, cy, 230, "star", t["portal"])
    arrow_r(d, x + 936, x + 980, cy + CARD_H / 2 - 10, labels=("vblank",))
    monitor(d, x + 984, cy + 10, ICE, t["mon2"], portrait=False)
    sy = cy + CARD_H + 64
    chips(d, x + 18, sy, t["chips"])
    # watchdog dialog, wired to the monitor it guards
    ww = text_w(t["wd"][1], 12) + 80
    wx, wy = x + 930 - ww, sy - 18
    my, mx = cy + 10 + 64 + 62, x + 1036
    d.add(f'<path d="M{wx + ww:g},{wy + 46:g}H{mx:g}V{my:g}" fill="none" stroke="{INK}" '
          f'stroke-width="2" stroke-dasharray="6 4"/>')
    for k, wk in enumerate((2, 6, 10, 14)):
        d.rect(mx + 1 - wk / 2, my - 6 + k * 2, wk, 2, INK)
    bx, by, bw, bh = mini_window(d, wx, wy, ww, 64, t["wd"][0])
    d.sprite("dog", bx + 10, by + 6, 2, INK)
    d.text(bx + 44, by + 22, t["wd"][1], 12, TEXT, 700)

    d.h = yy + h + 30
    d.o = saved
    desktop(d, clouds=((560, 14, 4), (760, 76, 3), (20, d.h - 70, 4), (880, d.h - 50, 3)),
            sparkles=((800, 40), (1180, y + 20), (20, y - 10), (640, d.h - 30)))
    d.o.extend(body)
    return d.save(os.path.join(HERE, f"singularity-{lang}.svg")), d.h


if __name__ == "__main__":
    for lang in T:
        print(lang, *draw(lang))
