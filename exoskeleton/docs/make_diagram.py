"""Draws singularity-en.svg / singularity-zh.svg: the stock path versus the EXOSKELETON path.

Numbers come from ../bench/results.json. Run:  python make_diagram.py [--no-mascot]
"""
import json, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ngo_kit import (Doc, HERE, INK, TEXT, MUTED, PAPER, RAIL, BEV_HI, BEV_LO, BEV_DARK, CYAN, ORCHID, PINK, ICE,
                     MARK, BLUE, TRACK, DANGER, ROSE, SHADOW, DIALOG, TITLE, text_w, bevel, window, arrow_r,
                     desktop, taskbar, title_block)

R = json.load(open(os.path.join(HERE, "..", "bench", "results.json"), encoding="utf-8"))
STOCK, EXO = R["stock"], R["game"][1]
FRAME_MS = 1000 / 60
MASCOT = os.path.join(HERE, "art", "kangel_peace.png")

T = {
    "en": dict(
        head="Two roads from a Unity 2018 game to a portrait screen",
        sub="same game · same GPU · same 4K 60 Hz monitor · every number is a PresentMon 2.6 measurement",
        balloon=f"lag {STOCK['p50']:.2f} → {EXO['p50']:.2f} ms!",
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
        balloon=f"延迟 {STOCK['p50']:.2f} → {EXO['p50']:.2f} ms！",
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


def card(d, x, y, w, h, icon, lines, kind="plain"):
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
        d.text(x + 14, y + 62 + i * 22, s, 12, c_body)
    if kind == "danger":
        d.rect(x + w - 28, y - 12, 22, 22, MARK, INK)
        d.text(x + w - 17, y + 5, "!", 16, INK, 700, "middle")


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


def balloon(d, x, y, text, tail_to):
    w, h = text_w(text, 16) + 40, 40
    tx, ty = tail_to
    d.rect(x + 4, y + 4, w, h, SHADOW)
    d.rect(x, y, w, h, PAPER, INK)
    d.add(f'<path d="M{x + w - 1:g},{y + 11:g} L{tx:g},{ty:g} L{x + w - 1:g},{y + 27:g}" fill="{PAPER}" '
          f'stroke="{INK}" stroke-width="2" stroke-linejoin="miter"/>')
    d.rect(x + w - 3, y + 12, 4, 14, PAPER)
    d.sprite("heart", x + 12, y + 14, 1.5, PINK)
    d.text(x + 30, y + 26, text, 16, INK, 700)


def draw(lang, mascot=True):
    t = T[lang]
    dy = 160
    d = Doc(1200, 960 + dy)
    desktop(d, clouds=((560, 14, 5), (1040, 250, 3), (560, 418 + dy, 4), (20, 880 + dy, 4), (880, 900 + dy, 3)),
            sparkles=((760, 36), (700, 104 + dy), (1180, 430 + dy), (20, 440 + dy), (640, 914 + dy), (420, 220)))
    title_block(d, t["head"], t["sub"])
    if mascot and os.path.exists(MASCOT):
        # the sprite is a bust with a flat bottom: window 1 covers it, the canvas edge trims the right
        d.add('<clipPath id="mascot"><rect x="0" y="0" width="1196" height="404"/></clipPath><g clip-path="url(#mascot)">')
        d.image(800, 18, 436, 386, MASCOT)
        d.add("</g>")
        bw = text_w(t["balloon"], 16) + 40
        balloon(d, 790 - bw, 142, t["balloon"], (846, 168))

    # window 1: stock, inactive, behind
    x, y, w, h = window(d, 30, 108 + dy, 1166, 318, t["w1"], t["w1_tag"], active=False)
    card(d, x + 22, y + 24, 206, 124, "note", t["game"])
    arrow_r(d, x + 236, x + 276, y + 86)
    card(d, x + 284, y + 24, 232, 124, "chain", t["blt"])
    arrow_r(d, x + 524, x + 564, y + 86)
    card(d, x + 572, y + 24, 252, 124, "stack", t["dwm"], "danger")
    arrow_r(d, x + 832, x + 1016, y + 86)
    monitor(d, x + 1030, y + 14, "#f6c3d3", t["mon1"])
    meter(d, x + 22, y + 196, t["meter"], STOCK["p50"], DANGER, t["m1"])

    # window 2: exoskeleton, active, in front
    x, y, w, h = window(d, 70, 452 + dy, 1100, 446, t["w2"], t["w2_tag"], active=True)
    card(d, x + 18, y + 24, 178, 124, "note", t["game2"])
    arrow_r(d, x + 202, x + 232, y + 86)
    card(d, x + 238, y + 24, 218, 124, "gear", t["dll"], "primary")
    arrow_r(d, x + 462, x + 492, y + 86)
    card(d, x + 498, y + 24, 160, 124, "spin", t["rot"])
    arrow_r(d, x + 664, x + 694, y + 86)
    card(d, x + 700, y + 24, 230, 124, "star", t["portal"])
    arrow_r(d, x + 936, x + 984, y + 86, labels=t["vblank"])
    monitor(d, x + 990, y + 14, ICE, t["mon2"])
    for i, s in enumerate(t["steps"]):
        sy = y + 176 + i * 30
        bevel(d, x + 18, sy, 22, 22, INK, PAPER, BEV_DARK)
        d.text(x + 29, sy + 16, str(i + 1), 12, PAPER, 700, "middle")
        d.text(x + 52, sy + 16, s, 12, TEXT)
    wx, wy = x + 560, y + 196
    d.add(f'<path d="M{wx + 334:g},{wy + 46:g}H{x + 1025:g}V{y + 196:g}" fill="none" stroke="{INK}" stroke-width="2" stroke-dasharray="6 4"/>')
    for k, ww in enumerate((2, 6, 10, 14)):
        d.rect(x + 1025 + 1 - ww / 2, y + 190 + k * 2, ww, 2, INK)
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

    taskbar(d, [(t["w1"], False), (t["w2"], True)], t["tray"])
    return d.save(os.path.join(HERE, f"singularity-{lang}.svg"))


if __name__ == "__main__":
    for lang in T:
        print(lang, draw(lang, "--no-mascot" not in sys.argv), "bytes")
