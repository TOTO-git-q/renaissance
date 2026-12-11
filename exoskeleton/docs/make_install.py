"""Draws install-en.svg / install-zh.svg: adding EXOSKELETON to a cabinet PC that already runs
amdaemon + MelonLoader/AquaMai (+ MuMod) and manages charts with MaiChartManager.

Run:  python make_install.py
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ngo_kit import (Doc, HERE, INK, TEXT, MUTED, PAPER, RAIL, DIALOG, MARK, PINK, ORCHID, BLUE, OK, DANGER, ROSE,
                     ICE, SHADOW, BEV_HI, BEV_DARK, text_w, wrap, bevel, mini_window, sticker, badge, arrow_d,
                     arrow_path, desktop, taskbar, title_block)

W = 1280
MX, MW = 40, 560          # main column
SX, SW = 680, 560         # side column
GAP = 46                  # vertical arrow between main nodes

# side-panel line roles: c = comment, k = plain, h = the line you change, n = new file
L = {}
L["en"] = dict(
    head="Already running amdaemon + MaiChartManager + AquaMai?",
    sub="Add EXOSKELETON without touching any of it: three files, four settings, one log line to check",
    yes="Yes", no="No",
    nodes=[
        ("start", "Your stack today",
         "start.bat brings up amdaemon through inject + mai2hook, then starts Sinmai.exe with MelonLoader + AquaMai "
         "(+ MuMod). Charts and mods come from MaiChartManager. None of this changes.",
         ("file", "start.bat", [("start /min inject -d -k mai2hook.dll amdaemon.exe ...", "k"),
                                ("sinmai.exe -monitor 2", "h"),
                                ("taskkill /f /im amdaemon.exe", "k")],
          "the -monitor number comes back in step 4")),
        ("step", "Close the game and amdaemon", "dxgi.dll is only read when Sinmai.exe starts.", None),
        ("ask", "Is there already a dxgi.dll next to Sinmai.exe? (ReShade, an older fix, another overlay)",
         "yes", ("card", "Rename it to dxgi.dll.bak",
                 "Only one dxgi.dll in the game folder can load. Rename it back to undo.")),
        ("step", "Copy three files next to Sinmai.exe",
         "From the release zip. MelonLoader's version.dll and dobby.dll stay; amdaemon, mai2hook and segatools are not touched.",
         ("file", "Package\\", [("Sinmai.exe", "k"), ("version.dll   MelonLoader", "c"), ("dobby.dll     MelonLoader", "c"),
                                ("Mods\\AquaMai.dll", "c"), ("dxgi.dll", "n"), ("singularity_watchdog.exe", "n"),
                                ("SinmaiFlip.ini", "n")], "")),
        ("ask", "Is the screen rotated to portrait in Windows display settings (90° or 270°)?",
         "no", ("card", "Then there is nothing to rotate",
                "The portal step is skipped and the log says “not portrait”. The game still runs on the upgraded "
                "flip-model swap chain.")),
        ("step", "AquaMai: a full-screen window at the panel's resolution",
         "EXOSKELETON only takes over windowed swap chains, and it rotates pixel for pixel, so the game has to render "
         "exactly the portrait resolution. Exclusive fullscreen is passed through untouched.",
         ("file", "AquaMai.toml", [("[GameSystem.Window]", "k"), ("Windowed = false", "h"),
                                         ("Width = 2160      ## your panel, portrait", "h"),
                                         ("Height = 3840", "h"), ("#ExclusiveFullscreen = false", "c")],
          "next to Sinmai.exe; MaiChartManager's AquaMai settings edit the same keys")),
        ("step", "Point -monitor at the portrait screen",
         "In start.bat: sinmai.exe -monitor N, where N is the portrait screen. Counting starts at 1.", None),
        ("ask", "Does AquaMai already own the sound card? ([GameSystem.Sound] EnableExclusive = true)",
         "yes", ("file", "SinmaiFlip.ini", [("[SinmaiFlip]", "k"), ("audio_mode=off", "h")],
                 "one owner per sound card. No → keep audio_mode=exclusive: 48 kHz, 16-bit, 4 ms")),
        ("step", "Leave AquaMai's frame lock commented out",
         "#[Tweaks.LockFrameRate] stays off. EXOSKELETON already paces every frame to the panel; two pacers fight.", None),
        ("step", "Laptop with two GPUs? (optional)",
         "Windows Settings → Display → Graphics → Sinmai.exe → the GPU wired to that screen. AquaMai's own notes ask for the same.", None),
        ("step", "Run start.bat as usual",
         "amdaemon comes up first, exactly as before. About 1.5 s into the game (frame 90) the screen blinks once: the "
         "panel switches to its native landscape scan-out and the portal covers it.", None),
        ("ask", "Does SinmaiFlip.log say “>>> PROJECT SINGULARITY ACTIVE!”?",
         "no", ("table", "SinmaiFlip.log says:", [
             ("... not portrait 90/270", "rotate the screen in Windows, or -monitor points at another screen"),
             ("no “UPGRADED v5.3 OK!”", "exclusive fullscreen is on, or the exe isn't named Sinmai.exe"),
             ("Watchdog failed to spawn", "singularity_watchdog.exe is missing next to dxgi.dll"),
             ("ACTIVE, picture small or off-center", "Width / Height don't match the panel"),
             ("ACTIVE, upside down", "rotate_flip180=1 in SinmaiFlip.ini"),
         ])),
        ("end", "Play", "When the game exits, even when it is killed, the watchdog turns the screen back to portrait. "
                        "Uninstall: delete dxgi.dll (and rename a .bak back).", None),
    ],
    tray="setup",
)
L["zh"] = dict(
    head="已经装好 amdaemon + MaiChartManager + AquaMai 那一套？",
    sub="一样都不用动，把 EXOSKELETON 加进去：放三个文件、改四处设置、看一行日志",
    yes="是", no="否",
    nodes=[
        ("start", "你现在的这一套",
         "start.bat 先用 inject + mai2hook 拉起 amdaemon，再开 Sinmai.exe，里面跑着 MelonLoader + AquaMai（+ MuMod）。"
         "谱面和 Mod 用 MaiChartManager 管。这些全都不用改。",
         ("file", "start.bat", [("start /min inject -d -k mai2hook.dll amdaemon.exe ...", "k"),
                                ("sinmai.exe -monitor 2", "h"),
                                ("taskkill /f /im amdaemon.exe", "k")],
          "第 4 步还会用到这个 -monitor 编号")),
        ("step", "先关掉游戏和 amdaemon", "dxgi.dll 只在 Sinmai.exe 启动时加载。", None),
        ("ask", "Sinmai.exe 旁边已经有一个 dxgi.dll 了？（ReShade、旧补丁、别的覆盖层）",
         "yes", ("card", "把它改名成 dxgi.dll.bak", "游戏目录里只能有一个 dxgi.dll 生效。想撤销就改回来。")),
        ("step", "把三个文件放到 Sinmai.exe 旁边",
         "从 Release 压缩包里拿。MelonLoader 的 version.dll 和 dobby.dll 照旧；amdaemon、mai2hook、segatools 一个都不碰。",
         ("file", "Package\\", [("Sinmai.exe", "k"), ("version.dll   MelonLoader", "c"), ("dobby.dll     MelonLoader", "c"),
                                ("Mods\\AquaMai.dll", "c"), ("dxgi.dll", "n"), ("singularity_watchdog.exe", "n"),
                                ("SinmaiFlip.ini", "n")], "")),
        ("ask", "Windows 显示设置里，这块屏转成竖屏了吗（90° 或 270°）？",
         "no", ("card", "那就没什么要转的",
                "传送门这一步会跳过，日志写“not portrait”。游戏照样跑在升级后的翻转模型交换链上。")),
        ("step", "AquaMai：全屏窗口，分辨率等于屏幕",
         "EXOSKELETON 只接管窗口模式的交换链，而且按像素 1:1 旋转，所以游戏的渲染分辨率必须正好是竖屏分辨率。"
         "独占全屏会被原样放行，等于没装。",
         ("file", "AquaMai.toml", [("[GameSystem.Window]", "k"), ("Windowed = false", "h"),
                                         ("Width = 2160      ## 你的屏幕，竖着量", "h"),
                                         ("Height = 3840", "h"), ("#ExclusiveFullscreen = false", "c")],
          "在 Sinmai.exe 旁边；用 MaiChartManager 的 AquaMai 设置改也是同几项")),
        ("step", "让 -monitor 指向竖屏",
         "start.bat 里 sinmai.exe -monitor N，N 是那块竖屏，从 1 开始数。", None),
        ("ask", "AquaMai 已经独占声卡了吗？（[GameSystem.Sound] EnableExclusive = true）",
         "yes", ("file", "SinmaiFlip.ini", [("[SinmaiFlip]", "k"), ("audio_mode=off", "h")],
                 "一块声卡只留一个主人。选“否”就保持 audio_mode=exclusive：48 kHz、16-bit、4 ms")),
        ("step", "AquaMai 的锁帧保持注释",
         "#[Tweaks.LockFrameRate] 别打开。EXOSKELETON 已经按屏幕节拍送每一帧，两个节拍器会打架。", None),
        ("step", "双显卡笔记本？（可选）",
         "Windows 设置 → 显示 → 显示卡 → Sinmai.exe → 选接着这块屏的那张显卡。AquaMai 自己的说明也是这么要求的。", None),
        ("step", "照常运行 start.bat",
         "amdaemon 还是先起来，和以前一模一样。进游戏约 1.5 秒（第 90 帧）屏幕会闪一下：显示器切回原生横向扫描，"
         "传送门窗口盖上来。", None),
        ("ask", "SinmaiFlip.log 里有“>>> PROJECT SINGULARITY ACTIVE!”这一行吗？",
         "no", ("table", "SinmaiFlip.log 里写的是：", [
             ("... not portrait 90/270", "去 Windows 里把屏转成竖屏，或 -monitor 指错了屏"),
             ("没有“UPGRADED v5.3 OK!”", "开着独占全屏，或者 exe 不叫 Sinmai.exe"),
             ("Watchdog failed to spawn", "dxgi.dll 旁边缺 singularity_watchdog.exe"),
             ("有 ACTIVE，但画面小或偏", "Width / Height 和屏幕分辨率对不上"),
             ("有 ACTIVE，但画面倒了", "SinmaiFlip.ini 里 rotate_flip180=1"),
         ])),
        ("end", "开玩", "游戏退出时，哪怕是被强杀，看门狗都会把屏幕转回竖屏。"
                       "卸载：删掉 dxgi.dll（之前有 .bak 的改回来）。", None),
    ],
    tray="setup",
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
    d.h = max(y, side_free) + 20
    d.o = saved
    desktop(d, clouds=((900, 14, 5), (1130, 70, 3), (620, d.h - 130, 4), (60, d.h - 100, 3)),
            sparkles=((1220, 40), (860, 96), (640, d.h - 70), (1200, d.h - 150)))
    title_block(d, t["head"], t["sub"])
    d.o.extend(body)
    taskbar(d, [("start.bat", False), ("Sinmai.exe", True)], t["tray"])
    return d.save(os.path.join(HERE, f"install-{lang}.svg")), d.h


if __name__ == "__main__":
    for lang in L:
        print(lang, *draw(lang))
