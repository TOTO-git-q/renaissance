"""Draws install-en.svg / install-zh.svg: adding EXOSKELETON to a cabinet PC that already runs
amdaemon + MelonLoader/AquaMai (+ MuMod) and manages charts with MaiChartManager.

Run:  python make_install.py
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ngo_kit import (Doc, HERE, INK, TEXT, MUTED, PAPER, RAIL, DIALOG, MARK, PINK, ORCHID, BLUE, OK, DANGER, ROSE,
                     ICE, SHADOW, BEV_HI, BEV_DARK, text_w, wrap, bevel, mini_window, sticker, badge, arrow_d,
                     arrow_path, desktop, title_block, qr_window)

W = 1280
MX, MW = 40, 560          # main column
SX, SW = 680, 560         # side column
GAP = 46                  # vertical arrow between main nodes

# side-panel line roles: c = comment, k = plain, h = the line you change, n = new file
L = {}
L["en"] = dict(
    head="Already running amdaemon + MCM + AquaMai?",
    sub="Keep all of it. Drop in three files, change a few lines, check one line in the log.",
    yes="Yes", no="No",
    nodes=[
        ("start", "What you already have",
         "start.bat brings up amdaemon through inject + mai2hook, then starts Sinmai.exe with MelonLoader + AquaMai "
         "(some setups also have MuMod). Charts and mods are managed in MCM. None of this needs to change.",
         ("file", "start.bat", [("start /min inject -d -k mai2hook.dll amdaemon.exe ...", "k"),
                                ("sinmai.exe -monitor 2", "h"),
                                ("taskkill /f /im amdaemon.exe", "k")],
          "step 4 changes this -monitor number")),
        ("step", "Close the game and amdaemon",
         "dxgi.dll is only loaded when Sinmai.exe starts, so dropping it in while the game runs does nothing.", None),
        ("ask", "Already a dxgi.dll next to Sinmai.exe? (ReShade, another patch)",
         "yes", ("card", "Rename it to dxgi.dll.bak",
                 "Only one dxgi.dll per folder gets loaded. Rename it back to switch back.")),
        ("step", "Drop three files next to Sinmai.exe",
         "dxgi.dll, singularity_watchdog.exe and SinmaiFlip.ini from the release zip. Leave MelonLoader's version.dll "
         "and dobby.dll alone; amdaemon, mai2hook and segatools aren't touched either.",
         ("file", "Package\\", [("Sinmai.exe", "k"), ("version.dll   MelonLoader", "c"), ("dobby.dll     MelonLoader", "c"),
                                ("Mods\\AquaMai.dll", "c"), ("dxgi.dll", "n"), ("singularity_watchdog.exe", "n"),
                                ("SinmaiFlip.ini", "n")], "")),
        ("ask", "Is this screen rotated to portrait in Windows display settings? (90° or 270°)",
         "no", ("card", "Not rotated: no portal",
                "The log says not portrait and the game keeps running on the upgraded flip-model swap chain.")),
        ("step", "AquaMai: full-screen window at the portrait resolution",
         "EXOSKELETON only takes over windowed swap chains and rotates pixel for pixel, so the render resolution has to "
         "match the portrait screen exactly. With exclusive fullscreen it just passes through and does nothing.",
         ("file", "AquaMai.toml", [("[GameSystem.Window]", "k"), ("Windowed = false", "h"),
                                   ("Width = 2160      ## your screen, portrait", "h"),
                                   ("Height = 3840", "h"), ("#ExclusiveFullscreen = false", "c")],
          "next to Sinmai.exe; MCM's AquaMai settings edit the same keys")),
        ("step", "Point -monitor at the portrait screen",
         "In start.bat: sinmai.exe -monitor N. N is which screen the portrait one is, counting from 1.", None),
        ("ask", "Is AquaMai's audio exclusive on? ([GameSystem.Sound] EnableExclusive = true)",
         "yes", ("file", "SinmaiFlip.ini", [("[SinmaiFlip]", "k"), ("audio_mode=off", "h")],
                 "only one of them can hold the sound card. If it's off, keep audio_mode=exclusive (48 kHz, 16-bit, 4 ms)")),
        ("step", "Keep AquaMai's frame lock off",
         "#[Tweaks.LockFrameRate] stays commented. EXOSKELETON already paces the frames; two pacers get in each other's way.", None),
        ("step", "Laptop with two GPUs: pick the GPU (optional)",
         "Settings → System → Display → Graphics → Sinmai.exe, pick the GPU wired to this screen. AquaMai's notes say the same.", None),
        ("step", "Run start.bat as usual",
         "amdaemon starts first like before. About 1.5 s into the game (frame 90) the screen blinks once: the monitor "
         "switches to native landscape scan-out and the portal covers it. That's normal.", None),
        ("ask", "Does SinmaiFlip.log have >>> PROJECT SINGULARITY ACTIVE!?",
         "no", ("table", "Check the log", [
             ("... not portrait 90/270", "the screen isn't rotated to portrait, or -monitor points at the wrong screen"),
             ("no UPGRADED v5.3 OK!", "exclusive fullscreen is on, or the exe isn't named Sinmai.exe"),
             ("Watchdog failed to spawn", "singularity_watchdog.exe is missing next to dxgi.dll"),
             ("ACTIVE, picture small or off-center", "Width / Height don't match the screen"),
             ("ACTIVE, upside down", "set rotate_flip180=1 in SinmaiFlip.ini"),
         ])),
        ("end", "Good to go",
         "When the game exits, even if it's killed, the watchdog rotates the screen back to portrait. "
         "To uninstall, delete dxgi.dll (and rename any .bak back).",
         ("qr", "主播的铁碗 · afdian", "scan to support on afdian")),
    ],
)
L["zh"] = dict(
    head="已经装了 amdaemon + MCM + AquaMai 那一大堆东西？",
    sub="原来的都不用动，丢三个文件、改几行配置，日志里看到一行就成了",
    yes="是", no="否",
    nodes=[
        ("start", "现在的环境",
         "start.bat 用 inject + mai2hook 拉起 amdaemon，再开 Sinmai.exe（MelonLoader + AquaMai，有的还带 MuMod），"
         "谱面和 Mod 用 MCM 管。这些都不用动。",
         ("file", "start.bat", [("start /min inject -d -k mai2hook.dll amdaemon.exe ...", "k"),
                                ("sinmai.exe -monitor 2", "h"),
                                ("taskkill /f /im amdaemon.exe", "k")],
          "第 4 步要改这里的 -monitor")),
        ("step", "关掉游戏和 amdaemon", "dxgi.dll 只在 Sinmai.exe 启动的时候加载，游戏开着放进去不生效。", None),
        ("ask", "Sinmai.exe 旁边已经有 dxgi.dll 了？（ReShade、别的补丁之类）",
         "yes", ("card", "改名成 dxgi.dll.bak", "同一个目录只有一个 dxgi.dll 会生效，想换回去再改回来就行。")),
        ("step", "把三个文件丢到 Sinmai.exe 旁边",
         "Release 压缩包里的 dxgi.dll、singularity_watchdog.exe、SinmaiFlip.ini。MelonLoader 的 version.dll、dobby.dll "
         "不用管，amdaemon、mai2hook、segatools 也不用碰。",
         ("file", "Package\\", [("Sinmai.exe", "k"), ("version.dll   MelonLoader", "c"), ("dobby.dll     MelonLoader", "c"),
                                ("Mods\\AquaMai.dll", "c"), ("dxgi.dll", "n"), ("singularity_watchdog.exe", "n"),
                                ("SinmaiFlip.ini", "n")], "")),
        ("ask", "Windows 显示设置里这块屏转成竖屏了吗？（90° 或 270°）",
         "no", ("card", "没转竖屏就不开传送门", "日志里会写 not portrait，游戏照样跑在升级后的翻转模型交换链上。")),
        ("step", "AquaMai 改成全屏窗口，分辨率填竖屏的",
         "EXOSKELETON 只接管窗口模式的交换链，而且是按像素 1:1 转的，所以渲染分辨率要和竖屏一模一样。"
         "开独占全屏的话它会直接放行，等于没装。",
         ("file", "AquaMai.toml", [("[GameSystem.Window]", "k"), ("Windowed = false", "h"),
                                   ("Width = 2160      ## 竖屏的分辨率", "h"),
                                   ("Height = 3840", "h"), ("#ExclusiveFullscreen = false", "c")],
          "在 Sinmai.exe 旁边，用 MCM 的 AquaMai 设置改也是这几项")),
        ("step", "-monitor 指到竖屏",
         "start.bat 里 sinmai.exe -monitor N，N 填竖屏是第几块屏，从 1 开始数。", None),
        ("ask", "AquaMai 开了音频独占吗？（[GameSystem.Sound] EnableExclusive = true）",
         "yes", ("file", "SinmaiFlip.ini", [("[SinmaiFlip]", "k"), ("audio_mode=off", "h")],
                 "声卡只能被一边独占。没开的话保持 audio_mode=exclusive（48 kHz、16-bit、4 ms）")),
        ("step", "AquaMai 的锁帧别开",
         "#[Tweaks.LockFrameRate] 保持注释，出帧节奏交给 EXOSKELETON，两边一起控会互相干扰。", None),
        ("step", "双显卡笔记本记得选显卡（可选）",
         "Windows 设置 → 系统 → 屏幕 → 显示卡 → Sinmai.exe，选接这块屏的那张。AquaMai 的说明里也是这么写的。", None),
        ("step", "照常跑 start.bat",
         "amdaemon 照常先起来。进游戏大概 1.5 秒（第 90 帧）屏幕会闪一下，是显示器切回原生横向扫描、传送门盖上来了，"
         "正常现象。", None),
        ("ask", "SinmaiFlip.log 里有 >>> PROJECT SINGULARITY ACTIVE! 吗？",
         "no", ("table", "对着日志查", [
             ("... not portrait 90/270", "屏幕没转竖屏，或者 -monitor 指错屏了"),
             ("没有 UPGRADED v5.3 OK!", "开了独占全屏，或者 exe 不叫 Sinmai.exe"),
             ("Watchdog failed to spawn", "dxgi.dll 旁边少了 singularity_watchdog.exe"),
             ("有 ACTIVE，画面小或者偏", "Width / Height 和屏幕分辨率没对上"),
             ("有 ACTIVE，画面倒了", "SinmaiFlip.ini 里改 rotate_flip180=1"),
         ])),
        ("end", "可以打了",
         "退游戏的时候（被强杀也一样）看门狗会把屏幕转回竖屏。不想用了删掉 dxgi.dll 就行，之前有 .bak 的改回来。",
         ("qr", "主播的铁碗", "爱发电扫码投喂")),
    ],
)

TITLE_PX, BODY_PX, LH = 16, 12, 17


def step_card(d, x, y, w, num, title, desc, measure=False, kind="step"):
    left = x + 14 + (34 if num else 0) + (34 if kind in ("start", "end") else 0)
    t_lines = wrap(title, TITLE_PX, x + w - 14 - left)
    d_lines = wrap(desc, BODY_PX, x + w - 14 - left)
    h = 14 + 20 * len(t_lines) + 6 + LH * len(d_lines) + 10
    if measure:
        return h
    if kind == "start":
        bevel(d, x, y, w, h, ICE)
    elif kind == "end":
        bevel(d, x, y, w, h, INK, PAPER, BEV_DARK)
    else:
        bevel(d, x, y, w, h)
    tc, bc = (PAPER, "#e6dcff") if kind == "end" else (INK, TEXT)
    if num:
        badge(d, x + 12, y + 12, str(num), 24)
    elif kind in ("start", "end"):
        d.sprite("heart" if kind == "end" else "folder", x + 14, y + 14, 2, PINK if kind == "end" else INK)
    for i, s in enumerate(t_lines):
        d.text(left, y + 30 + i * 20, s, TITLE_PX, tc, 700)
    ty = y + 14 + 20 * len(t_lines) + 6
    for i, s in enumerate(d_lines):
        d.text(left, ty + 12 + i * LH, s, BODY_PX, bc)
    return h


def button(d, x, y, label, w=74):
    bevel(d, x, y, w, 26)
    d.text(x + w / 2, y + 18, label, 12, INK, 700, "middle")


def ask_box(d, x, y, w, q, yes, no, side_answer, measure=False):
    q_lines = wrap(q, 14, w - 8 - 64 - 16)
    h = 31 + 16 + max(len(q_lines) * 19, 36) + 14 + 26 + 14
    if measure:
        return h, None
    bx, by, bw, bh = mini_window(d, x, y, w, h, "?")
    d.rect(bx + 14, by + 14, 34, 34, MARK, INK)
    d.text(bx + 31, by + 38, "?", 24, INK, 700, "middle")
    for i, s in enumerate(q_lines):
        d.text(bx + 64, by + 28 + i * 19, s, 14, INK, 700)
    yb = y + h - 40
    # the answer that goes sideways sits on the right, nearest its arrow
    side_lbl, down_lbl = (yes, no) if side_answer == "yes" else (no, yes)
    button(d, x + w - 14 - 74, yb, side_lbl)
    button(d, x + w - 14 - 74 - 10 - 74, yb, down_lbl)
    return h, (x + w - 14 - 37, yb + 13, side_lbl, down_lbl)


def side_panel(d, x, y, spec, measure=False):
    kind = spec[0]
    if kind == "qr":
        w, h = qr_window(d, x, y, spec[1], spec[2], measure=measure)
        return h
    if kind == "card":
        _, title, desc = spec
        return step_card(d, x, y, SW, None, title, desc, measure)
    if kind == "file":
        _, name, lines, note = spec
        note_lines = wrap(note, 12, SW - 20) if note else []
        h = 31 + 14 + len(lines) * 22 + 10 + 4
        total = h + (10 + len(note_lines) * LH if note_lines else 0)
        if measure:
            return total
        bx, by, bw, bh = mini_window(d, x, y, SW, h, name, PAPER)
        for i, (s, role) in enumerate(lines):
            ly = by + 14 + i * 22
            if role == "h":
                d.rect(bx + 8, ly - 2, bw - 16, 22, MARK)
            if role == "n":
                sticker(d, bx + bw - 56, ly, "NEW")
            d.text(bx + 34, ly + 14, s, 12, MUTED if role == "c" else INK, 700 if role in ("h", "n") else 400)
            d.text(bx + 22, ly + 14, "+" if role == "n" else "", 12, OK, 700, "end")
        for i, s in enumerate(note_lines):
            d.text(x + 4, y + h + 22 + i * LH, s, 12, MUTED)
        return total
    if kind == "table":
        _, title, rows = spec
        colA = 200
        rendered = [(wrap(a, 12, colA - 16), wrap(b, 12, SW - 8 - colA - 24)) for a, b in rows]
        h = 31 + 10 + sum(max(len(a), len(b)) * LH + 14 for a, b in rendered) + 8
        if measure:
            return h
        bx, by, bw, bh = mini_window(d, x, y, SW, h, title, PAPER)
        ry = by + 10
        for k, (a, b) in enumerate(rendered):
            rh = max(len(a), len(b)) * LH + 14
            if k:
                d.rect(bx + 8, ry - 1, bw - 16, 2, RAIL)
            for i, s in enumerate(a):
                d.text(bx + 12, ry + 16 + i * LH, s, 12, DANGER, 700)
            d.text(bx + colA, ry + 16, "→", 12, MUTED)
            for i, s in enumerate(b):
                d.text(bx + colA + 20, ry + 16 + i * LH, s, 12, TEXT)
            ry += rh
        return h


def draw(lang):
    t = L[lang]
    d = Doc(W, 4000)
    body, saved = [], d.o
    d.o = body
    y = 116
    n = 0
    prev_bottom = None
    side_free = 0  # the side column can run past its own row while the main column has no side panel
    for node in t["nodes"]:
        kind = node[0]
        if kind == "ask":
            _, q, side_ans, side = node
            mh, _ = ask_box(d, MX, 0, MW, q, t["yes"], t["no"], side_ans, measure=True)
        else:
            _, title, desc, side = node
            mh = step_card(d, MX, 0, MW, None if kind in ("start", "end") else n + 1, title, desc, measure=True, kind=kind)
        sh = side_panel(d, SX, 0, side, measure=True) if side else 0
        if side:
            y = max(y, side_free)
        if prev_bottom is not None:
            arrow_d(d, MX + 60, prev_bottom + 4, y - 4)
            if prev_down:
                d.text(MX + 74, (prev_bottom + y) / 2 + 5, prev_down, 12, MUTED, 700)
        prev_down = None
        if kind == "ask":
            _, (bx, byy, side_lbl, down_lbl) = ask_box(d, MX, y, MW, q, t["yes"], t["no"], side_ans)
            side_y = y
            side_panel(d, SX, side_y, side)
            arrow_path(d, [(MX + MW + 4, y + 50), (SX - 4, y + 50)])
            d.text((MX + MW + SX) / 2, y + 42, side_lbl, 12, INK, 700, "middle")
            prev_down = down_lbl
        else:
            if kind == "step":
                n += 1
            step_card(d, MX, y, MW, None if kind in ("start", "end") else n, title, desc, kind=kind)
            if side:
                side_panel(d, SX, y, side)
                d.add(f'<path d="M{MX + MW + 4},{y + 28}H{SX - 6}" fill="none" stroke="{INK}" stroke-width="2" '
                      f'stroke-dasharray="6 4"/>')
        prev_bottom = y + mh
        if side:
            side_free = y + sh + 30
        y += mh + GAP
    d.h = max(y - GAP, side_free - 30) + 34
    d.o = saved
    desktop(d, clouds=((900, 14, 5), (1130, 70, 3), (620, d.h - 130, 4), (60, d.h - 100, 3)),
            sparkles=((1220, 40), (860, 96), (640, d.h - 70), (1200, d.h - 150)))
    title_block(d, t["head"], t["sub"])
    d.o.extend(body)
    return d.save(os.path.join(HERE, f"install-{lang}.svg")), d.h


if __name__ == "__main__":
    for lang in L:
        print(lang, *draw(lang))
