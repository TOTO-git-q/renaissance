"""Draws docs/singularity-en.svg and docs/singularity-zh.svg. Numbers come from ../bench/results.json."""
import json, os

HERE = os.path.dirname(os.path.abspath(__file__))
R = json.load(open(os.path.join(HERE, "..", "bench", "results.json"), encoding="utf-8"))
STOCK, EXO = R["stock"], R["game"][1]

C = dict(bg="#0b1020", lane="#10172a", box="#141c31", stroke="#2c3650", text="#e6edf3", muted="#97a3b6",
         faint="#5d6880", red="#f2706a", red_fill="#2b1418", blue="#5ea8ff", blue_fill="#0f2442", arrow="#6f7c93")

T = {
    "en": dict(
        font="Segoe UI, -apple-system, Helvetica, Arial, sans-serif",
        title="Two roads from a Unity 2018 game to a portrait screen",
        sub="Same game, same GPU, same 4K 60 Hz monitor. Every number below is a PresentMon 2.6 measurement.",
        stock="STOCK", stock_tag="every frame detours through the desktop compositor",
        exo="EXOSKELETON", exo_tag="the monitor scans the game's frame out directly",
        game=("Unity 2018 game", "D3D11", "draws 2160×3840"),
        blt=("BitBlt swap chain", "SWAP_EFFECT_DISCARD", "what Unity 2018 creates"),
        dwm=("DWM compositor", "copies each frame through GDI,", "rotates it 270°, waits for the desktop clock"),
        mon1=("Windows: portrait", "rotation done by DWM"),
        chip1=f"Composed: Copy with GPU GDI  ·  median {STOCK['p50']:.1f} ms  ·  {STOCK['p50'] / (1000 / 60):.1f} frames behind your hands",
        game2=("Unity 2018 game", "unchanged", "draws 2160×3840"),
        dll=("dxgi.dll", "dropped next to the game exe,", "takes over CreateSwapChain"),
        rot=("Rotate pass", "one HLSL draw", "90° or 270°"),
        portal=("Portal swap chain", "3840×2160 FLIP_DISCARD", "SCALING_NONE, topmost"),
        vblank="present|on vblank",
        mon2=("Windows: native landscape", "rotation done by our shader"),
        steps=["① after 90 frames, arm the watchdog",
               "② switch the monitor to its native landscape scan-out",
               "③ open a borderless portal over it; rotate each frame in",
               "④ present in step with the panel's own vblank"],
        note2="Measured on v4.1 with the tearing present (singularity_tearing=1). v5.3 defaults to a vsync present; see the README.",
        wd=("singularity_watchdog.exe", "armed before the switch; if the game exits", "or is killed, it puts the monitor back to portrait"),
        chip2=f"Hardware: Independent Flip  ·  median {EXO['p50']:.2f} ms  ·  {EXO['dropped']} of {EXO['frames']:,} frames dropped",
    ),
    "zh": dict(
        font="Microsoft YaHei, PingFang SC, Noto Sans CJK SC, Segoe UI, sans-serif",
        title="Unity 2018 游戏到竖屏的两条路",
        sub="同一个游戏、同一块显卡、同一台 4K 60 Hz 显示器。下面每个数字都是 PresentMon 2.6 实测。",
        stock="原版", stock_tag="每一帧都要绕道桌面合成器",
        exo="EXOSKELETON", exo_tag="显示器直接扫描出游戏那一帧",
        game=("Unity 2018 游戏", "D3D11", "画 2160×3840"),
        blt=("BitBlt 交换链", "SWAP_EFFECT_DISCARD", "Unity 2018 默认就是它"),
        dwm=("DWM 桌面合成器", "每帧经 GDI 拷贝一遍，", "旋转 270°，再等桌面节拍"),
        mon1=("Windows：竖屏", "旋转由 DWM 做"),
        chip1=f"Composed: Copy with GPU GDI  ·  中位延迟 {STOCK['p50']:.1f} ms  ·  比你的手慢 {STOCK['p50'] / (1000 / 60):.1f} 帧",
        game2=("Unity 2018 游戏", "不改一个字节", "照样画 2160×3840"),
        dll=("dxgi.dll", "放在游戏 exe 旁边，", "接管 CreateSwapChain"),
        rot=("旋转", "一次 HLSL 绘制", "转 90° 或 270°"),
        portal=("传送门交换链", "3840×2160 FLIP_DISCARD", "SCALING_NONE，置顶"),
        vblank="对准|vblank",
        mon2=("Windows：原生横屏", "旋转由我们的着色器做"),
        steps=["① 开局 90 帧后，先挂好看门狗",
               "② 把显示器切回原生横向扫描",
               "③ 盖上无边框传送门窗口，每帧转好放进去",
               "④ 对准显示器自己的 vblank 提交"],
        note2="实测版本为 v4.1，撕裂提交模式（singularity_tearing=1）；v5.3 默认改为垂直同步提交，详见 README。",
        wd=("singularity_watchdog.exe", "切换前就挂好；游戏退出或被强杀，", "它负责把显示器转回竖屏"),
        chip2=f"Hardware: Independent Flip  ·  中位延迟 {EXO['p50']:.2f} ms  ·  {EXO['frames']:,} 帧丢 {EXO['dropped']} 帧",
    ),
}


def box(x, y, w, h, lines, kind="plain"):
    fill, stroke = {"plain": (C["box"], C["stroke"]), "red": (C["red_fill"], C["red"]),
                    "blue": (C["blue_fill"], C["blue"])}[kind]
    out = [f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="12" fill="{fill}" stroke="{stroke}" stroke-width="1.5"/>']
    ty = y + 32
    for i, s in enumerate(lines):
        if i == 0:
            out.append(f'<text x="{x + 16}" y="{ty}" font-size="16" font-weight="600" fill="{C["text"]}">{s}</text>')
            ty += 24
        else:
            mono = "_" in s and all(ord(ch) < 0x2E80 for ch in s)
            fam = ' font-family="Cascadia Mono, Consolas, Menlo, monospace"' if mono else ""
            out.append(f'<text x="{x + 16}" y="{ty}" font-size="12.5"{fam} fill="{C["muted"]}">{s}</text>')
            ty += 19
    return out


def arrow(x1, y, x2, label=None):
    out = [f'<line x1="{x1}" y1="{y}" x2="{x2 - 7}" y2="{y}" stroke="{C["arrow"]}" stroke-width="2"/>',
           f'<path d="M{x2},{y} l-9,-5 v10 z" fill="{C["arrow"]}"/>']
    if label:
        for i, part in enumerate(label.split("|")):
            out.append(f'<text x="{(x1 + x2) / 2}" y="{y + 22 + i * 15}" font-size="11" text-anchor="middle" fill="{C["muted"]}">{part}</text>')
    return out


def monitor(x, y, caption, kind):
    col = C["red"] if kind == "red" else C["blue"]
    out = [f'<rect x="{x}" y="{y}" width="84" height="140" rx="8" fill="#0d1322" stroke="{C["text"]}" stroke-width="2"/>',
           f'<rect x="{x + 6}" y="{y + 6}" width="72" height="128" rx="4" fill="{col}" fill-opacity="0.16"/>',
           f'<rect x="{x + 34}" y="{y + 140}" width="16" height="12" fill="{C["text"]}"/>',
           f'<rect x="{x + 18}" y="{y + 152}" width="48" height="4" rx="2" fill="{C["text"]}"/>']
    # scan-out direction: the panel's native raster runs along its long edge
    for i in range(6):
        yy = y + 22 + i * 18
        out.append(f'<line x1="{x + 14}" y1="{yy}" x2="{x + 70}" y2="{yy}" stroke="{col}" stroke-opacity="0.5" stroke-width="1.5"/>')
    out.append(f'<text x="{x + 42}" y="{y + 180}" font-size="12.5" font-weight="600" text-anchor="middle" fill="{C["text"]}">{caption[0]}</text>')
    out.append(f'<text x="{x + 42}" y="{y + 198}" font-size="11.5" text-anchor="middle" fill="{C["muted"]}">{caption[1]}</text>')
    return out


def chip(x, y, text, kind):
    col, fill = (C["red"], C["red_fill"]) if kind == "red" else (C["blue"], C["blue_fill"])
    w = 16 + len(text) * (7.6 if text.isascii() else 9.4)
    return [f'<rect x="{x}" y="{y}" width="{w:.0f}" height="34" rx="17" fill="{fill}" stroke="{col}" stroke-width="1.2"/>',
            f'<circle cx="{x + 18}" cy="{y + 17}" r="4.5" fill="{col}"/>',
            f'<text x="{x + 32}" y="{y + 22}" font-size="13.5" font-weight="600" fill="{col}">{text}</text>']


def draw(lang):
    t = T[lang]
    W, H = 1200, 820
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" font-family="{t["font"]}">',
         f'<rect width="{W}" height="{H}" rx="20" fill="{C["bg"]}"/>',
         f'<text x="44" y="58" font-size="24" font-weight="700" fill="{C["text"]}">{t["title"]}</text>',
         f'<text x="44" y="86" font-size="14" fill="{C["muted"]}">{t["sub"]}</text>']
    # lane 1: stock
    o.append(f'<rect x="24" y="112" width="1152" height="262" rx="16" fill="{C["lane"]}"/>')
    o.append(f'<text x="48" y="144" font-size="13" font-weight="700" letter-spacing="2" fill="{C["red"]}">{t["stock"]}</text>')
    o.append(f'<text x="{48 + len(t["stock"]) * (11 if t["stock"].isascii() else 16) + 14}" y="144" font-size="13" fill="{C["muted"]}">{t["stock_tag"]}</text>')
    o += box(48, 168, 200, 116, t["game"])
    o += arrow(248, 226, 292)
    o += box(292, 168, 236, 116, t["blt"])
    o += arrow(528, 226, 572)
    o += box(572, 168, 330, 116, t["dwm"], "red")
    o += arrow(902, 226, 1010)
    o += monitor(1040, 150, t["mon1"], "red")
    o += chip(48, 312, t["chip1"], "red")
    # lane 2: exoskeleton
    o.append(f'<rect x="24" y="394" width="1152" height="402" rx="16" fill="{C["lane"]}"/>')
    o.append(f'<text x="48" y="426" font-size="13" font-weight="700" letter-spacing="2" fill="{C["blue"]}">{t["exo"]}</text>')
    o.append(f'<text x="{48 + 11 * 11 + 22}" y="426" font-size="13" fill="{C["muted"]}">{t["exo_tag"]}</text>')
    o += box(48, 450, 170, 116, t["game2"])
    o += arrow(218, 508, 248)
    o += box(248, 450, 250, 116, t["dll"], "blue")
    o += arrow(498, 508, 528)
    o += box(528, 450, 160, 116, t["rot"])
    o += arrow(688, 508, 718)
    o += box(718, 450, 230, 116, t["portal"])
    o += arrow(948, 508, 1036, t["vblank"])
    o += monitor(1040, 432, t["mon2"], "blue")
    for i, s in enumerate(t["steps"]):
        o.append(f'<text x="48" y="{614 + i * 26}" font-size="13.5" fill="{C["text"]}">{s}</text>')
    o.append(f'<rect x="660" y="600" width="300" height="92" rx="12" fill="{C["box"]}" stroke="{C["faint"]}" stroke-dasharray="5 4" stroke-width="1.5"/>')
    o.append(f'<text x="676" y="628" font-size="14" font-weight="600" font-family="Cascadia Mono, Consolas, Menlo, monospace" fill="{C["text"]}">{t["wd"][0]}</text>')
    o.append(f'<text x="676" y="650" font-size="12" fill="{C["muted"]}">{t["wd"][1]}</text>')
    o.append(f'<text x="676" y="669" font-size="12" fill="{C["muted"]}">{t["wd"][2]}</text>')
    o.append(f'<path d="M930,600 V580 H1030" fill="none" stroke="{C["faint"]}" stroke-dasharray="5 4" stroke-width="1.5"/>')
    o.append(f'<path d="M1039,580 l-9,-5 v10 z" fill="{C["faint"]}"/>')
    o += chip(48, 720, t["chip2"], "blue")
    o.append(f'<text x="50" y="776" font-size="11.5" fill="{C["muted"]}">{t["note2"]}</text>')
    o.append("</svg>")
    with open(os.path.join(HERE, f"singularity-{lang}.svg"), "w", encoding="utf-8", newline="\n") as fh:
        fh.write("\n".join(o) + "\n")


for lang in T:
    draw(lang)
print("ok")
