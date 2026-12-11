"""Draws functions-en.svg / functions-zh.svg: every function in EXOSKELETON v5.3, grouped by the thread
or process it runs on. Yellow "v5.3" stickers mark what the last update (2026-12-09) changed.

Run:  python make_functions.py
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ngo_kit import (Doc, HERE, INK, TEXT, MUTED, PAPER, RAIL, PANEL, BEV_DARK, MARK, PINK, ORCHID, BEV_HI, BEV_LO,
                     WIN_CHROME, text_w, wrap, bevel, window, sticker, badge, arrow_d, arrow_r, desktop,
                     title_block, qr_window)

W = 1280
L = {}

L["en"] = dict(
    head="EXOSKELETON v5.3: every function, by thread",
    sub="src/exoskeleton.cpp (2,427 lines) · audio_exo.h (705) · singularity_watchdog.cpp (119) · "
        "yellow v5.3 = changed in the last update, 2026-12-09",
    w1=("① dxgi.dll exports", "what Windows and mods call"),
    r1=[("DllMain", "Creates one lock. Never touches the display here: the loader lock is held.", 0),
        ("_fwd_* × 17", "Naked-asm forwarders. The first call loads the real System32 dxgi.dll; after that each jumps straight to the original.", 0),
        ("_hook_CreateDXGIFactory / 1 / 2", "Build the real factory, then hand it to PatchFactoryVTable (③).", 0),
        ("ExoskeletonQueryState  @21", "64-byte live state for mods: video paced, portal live, audio armed / exclusive, RT boost, tearing, present count.", 0),
        ("ExoskeletonSetBootHold  @22", "A boot overlay can hold the portal back. It launches as soon as the hold is released, or by itself after 5,400 frames.", 0)],
    w2=("② first call · init", "runs once, inside a critical section"),
    r2=[("EnsureRealDxgiLoaded", "LoadLibrary System32\\dxgi.dll and resolve all 20 originals.", 0),
        ("LoadConfigAndOpenLog", "Read SinmaiFlip.ini. Arm only inside Sinmai.exe (or with any_process=1). Open SinmaiFlip.log.", 0),
        ("LoadDynamicOsApis", "Look up D3DKMT vblank and scanline, NtSetTimerResolution, MMCSS and DWM at run time.", 0),
        ("ApplyProcessRtBoost", "0.5 ms system timer, HIGH_PRIORITY_CLASS.", 0),
        ("ExoAudioInstallAsync", "Start the audio hook worker (⑧).", 0),
        ("startup self-heal", "If a crash left target_display in landscape, turn it back to portrait before Unity reads the screen size.", 0)],
    w3=("③ swap-chain factory", "the game's device thread, once"),
    r3=[("PatchFactoryVTable", "IDXGIFactory slot 10 → Hooked_CreateSwapChain\nIDXGIFactory2 slot 15 → Hooked_CreateSwapChainForHwnd", 0),
        ("Hooked_CreateSwapChain (ForHwnd)", "Only in the armed process, only for a windowed request. Exclusive fullscreen passes through untouched.", 0),
        ("CreateUpgradedFlipSwapChain", "ExoAudioEnsureReady (150 ms) before CRIWare opens audio\nMMCSS “Games” on the calling UI / judge thread\n"
         "real chain: FLIP_DISCARD × 3, waitable, tearing if supported; each step has a fallback\na shadow texture + SRV for the game to draw into", 0)],
    r3_out=("ShadowFlipSwapChain", "handed back to Unity as its IDXGISwapChain3"),
    gap_ab="_hook_* → PatchFactoryVTable",
    gap_bc="Unity draws into the shadow texture, then calls Present",
    w4=("④ ShadowFlipSwapChain", "the game's render thread, every frame"),
    h4a="Present / Present1 → DoPresent",
    r4a=[("EnsureRenderThreadMmcss", "MMCSS “Games” on the render thread, once.", 0),
         ("MaybeLaunchSingularityPortal", "From frame 90 (singularity_delay_frames). The monitor must be rotated 90° or 270° (DetectMonitorDxgiRotation). CompileRotateShaders, then start the portal thread (⑤).", 0),
         ("MaybeFinalizeSingularitySwapChain", "Once ⑤ is ready: CreateSwapChainForHwnd on the portal, 3840×2160, FLIP_DISCARD + SCALING_NONE. MaxFrameLatency 1, every initial waitable token drained. Bind D3DKMT to that display.", 1),
         ("BlitRotatedToRtv → Flush", "One full-screen triangle; PSMain90 / PSMain270 Load() each texel 1:1, no scaling. Every D3D11 state it touches is saved and restored.", 0),
         ("present", "default: Present(1, 0), then wait on the waitable (not alertable)\n"
          "singularity_tearing=1: D3DKMTWaitForVerticalBlankEvent → Present(0, ALLOW_TEARING); if that fails, Present(1, 0)", 1),
         ("guards", "OCCLUDED → raise the portal, tell Unity S_OK\n60 failed presents in a row → TeardownSingularityPortal, back to the game's own chain\n"
          "LogFlush hits the disk only on warnings: zero I/O while playing", 1),
         ("fallback path", "Before the portal, or on a landscape monitor: copy / resolve the shadow into the real back buffer, paced by scanline, waitable or native.", 0)],
    h4b="other methods",
    r4b=[("GetBuffer(0)", "Hands Unity the shadow texture.", 0),
         ("Present(DXGI_PRESENT_TEST)", "Asks the portal, not the game window buried under it.", 1),
         ("GetDesc", "Reports the original description, so Unity sees what it asked for.", 0),
         ("ResizeBuffers", "Ignores the width ↔ height flip the switch causes. A real resolution change tears the portal down, then rebuilds the buffers and the shadow.", 0),
         ("GetContainingOutput · GetFrameStatistics · GetLastPresentCount", "Answered by the portal once it is live.", 0),
         ("TeardownSingularityPortal", "Release the portal chain, stop ⑤, remove ⑥, RestoreDisplayOrientationOnce.", 0)],
    gap_cd="MaybeLaunchSingularityPortal → CreateThread",
    w5=("⑤ portal thread", "pure Win32, never touches D3D"),
    r5=[("EnumDisplaySettingsW", "Snapshot the portrait mode.", 0),
        ("SpawnRestoreWatchdog", "Start ⑦ with an inheritable process handle. If that fails, abort: never rotate without a guard.", 0),
        ("InstallUnityShield", "Subclass the game window (⑥).", 0),
        ("ChangeDisplaySettingsExW", "Orientation 0, width ↔ height. Settle 450 ms.", 0),
        ("CreateWindowExW", "A TOPMOST, NOACTIVATE popup over the whole panel; a 1 s timer.", 1),
        ("PortalWndProc", "RAISE or timer → EnsurePortalAboveUnity (Z-heal). Keys are forwarded to Unity. QUIT → DestroyWindow.", 1)],
    w6=("⑥ UnityShieldWndProc", "game window shield"),
    r6=[("swallow", "WM_DISPLAYCHANGE, WM_DPICHANGED, and the width ↔ height WM_SIZE / WINDOWPOS storm of the switch.", 0),
        ("raise", "On activate, focus or move: post RAISE to the portal.", 1),
        ("restore", "WM_CLOSE / WM_DESTROY → RestoreDisplayOrientationOnce (compare-and-swap, 3 tries).", 0)],
    w7=("⑦ singularity_watchdog.exe", ""),
    r7=[("mainCRTStartup", "A separate 3.5 KB process, no CRT. Args: H:<handle> or PID, orientation, width, height, Hz, device.", 0),
        ("wait", "Blocks until the game has really exited. If the wait itself fails, it gives up instead of touching a live game.", 0),
        ("restore", "Then up to 5 tries: ChangeDisplaySettingsExW back to portrait.", 0)],
    gap_e="started by ② ExoAudioInstallAsync, awaited by ③ ExoAudioEnsureReady",
    w8=("⑧ audio", "audio_exo.h, its own worker thread"),
    r8=[("InstallAudioExoThreadProc", "Pin MMDevApi.dll; patch IMMDevice::Activate (slot 3) once, process-wide.", 0),
        ("Hooked_MMDevice_Activate", "Output devices only: wrap the IAudioClient the game asked for.", 0),
        ("ExoAudioClient", "Initialize: exclusive 48 kHz 16-bit PCM, 4 ms (3–20), alignment retry\nraw_shared: RAW stream option, skips OEM effects\n"
         "IsFormatSupported: yes when the device takes 16-bit exclusive", 0),
        ("ExoAudioRenderClient", "GetBuffer: a staging buffer in the game's own format\nReleaseBuffer: SSE2 Float32 / Int32 / Int24 → Int16; MMCSS “Pro Audio”", 0)],
    w9=("v5.3 · 2026-12-09", "what the last update changed"),
    r9=["Default pacing: singularity_tearing 1 → 0 and the JIT delay off. Present(1, 0) + waitable, MaxFrameLatency 1.",
        "Waits are no longer alertable; every initial waitable token is drained.",
        "Z-heal: the shield and a 1 s timer raise the portal again if the game window jumps above it.",
        "Present(DXGI_PRESENT_TEST) asks the portal.",
        "Present failures: tearing falls back to Present(1, 0); OCCLUDED raises the portal; 60 failures hand back to the game's chain.",
        "LogFlush: warnings reach the disk at once; nothing is written during normal play."],
    w10=("shared helpers", ""),
    r10="RestoreDisplayOrientationOnce · EnsurePortalAboveUnity · AuditDesktopOverlaps · DetectMonitorRefreshPeriodUs · "
        "RefreshKmtMonitorBinding · CloseKmtAdapter · HighPrecisionDelayUs · CheckTearingSupport · CreateShadowTextureAndSrv · "
        "RebuildCachedBackRtv · ToFlipCompatibleFormat · LogWindowGeometry · LogRaw / LogFlush · "
        "zero-CRT memset / memcpy / new / delete",
    qr=("主播的铁碗 · afdian", "scan to support on afdian"),
)

L["zh"] = dict(
    head="EXOSKELETON v5.3 全部函数，按线程分",
    sub="src/exoskeleton.cpp（2,427 行）· audio_exo.h（705 行）· singularity_watchdog.cpp（119 行）· "
        "黄色 v5.3 = 最后一次更新（2026-12-09）改过的地方",
    w1=("① dxgi.dll 导出", "Windows 和 Mod 直接调用的入口"),
    r1=[("DllMain", "只建一把锁。这里拿着加载器锁，绝不动显示器。", 0),
        ("_fwd_* × 17", "17 个裸汇编转发：第一次调用时加载 System32 里的真 dxgi.dll，之后直接跳到原函数。", 0),
        ("_hook_CreateDXGIFactory / 1 / 2", "先造出真工厂，再交给 PatchFactoryVTable（③）。", 0),
        ("ExoskeletonQueryState  @21", "给 Mod 读的 64 字节实时状态：画面接管、传送门、音频独占、RT 加速、撕裂、提交帧数。", 0),
        ("ExoskeletonSetBootHold  @22", "启动动画可以先按住传送门：一松开就启动，最多按住 5,400 帧。", 0)],
    w2=("② 第一次调用 · 初始化", "只跑一次，在临界区里"),
    r2=[("EnsureRealDxgiLoaded", "加载 System32\\dxgi.dll，解析全部 20 个原函数。", 0),
        ("LoadConfigAndOpenLog", "读 SinmaiFlip.ini。只在 Sinmai.exe（或 any_process=1）里启用，打开 SinmaiFlip.log。", 0),
        ("LoadDynamicOsApis", "运行时才去找 D3DKMT 垂直同步与扫描线、NtSetTimerResolution、MMCSS 和 DWM。", 0),
        ("ApplyProcessRtBoost", "系统计时器调到 0.5 ms，进程优先级调到 HIGH。", 0),
        ("ExoAudioInstallAsync", "启动音频钩子的工作线程（⑧）。", 0),
        ("开机自愈", "如果上次崩溃把 target_display 留在了横屏，在 Unity 读屏幕尺寸之前先转回竖屏。", 0)],
    w3=("③ 交换链工厂", "游戏建设备的线程，只走一次"),
    r3=[("PatchFactoryVTable", "IDXGIFactory 第 10 格 → Hooked_CreateSwapChain\nIDXGIFactory2 第 15 格 → Hooked_CreateSwapChainForHwnd", 0),
        ("Hooked_CreateSwapChain (ForHwnd)", "只在启用的进程里、只接窗口模式的请求。独占全屏原样放行。", 0),
        ("CreateUpgradedFlipSwapChain", "先 ExoAudioEnsureReady（最多等 150 ms），赶在 CRIWare 开音频之前\n调用它的 UI / 判定线程挂上 MMCSS “Games”\n"
         "真交换链：FLIP_DISCARD × 3、可等待对象、支持就开撕裂，每一步都有退路\n建一张影子纹理 + SRV，让游戏往里画", 0)],
    r3_out=("ShadowFlipSwapChain", "以 IDXGISwapChain3 的身份交还给 Unity"),
    gap_ab="_hook_* → PatchFactoryVTable",
    gap_bc="Unity 往影子纹理里画，画完调用 Present",
    w4=("④ ShadowFlipSwapChain", "游戏渲染线程，每帧都走"),
    h4a="Present / Present1 → DoPresent",
    r4a=[("EnsureRenderThreadMmcss", "渲染线程挂上 MMCSS “Games”，只做一次。", 0),
         ("MaybeLaunchSingularityPortal", "从第 90 帧起（singularity_delay_frames）。显示器必须是转了 90° 或 270° 的竖屏（DetectMonitorDxgiRotation）。先编译旋转着色器，再启动传送门线程（⑤）。", 0),
         ("MaybeFinalizeSingularitySwapChain", "⑤ 就绪后：在传送门窗口上 CreateSwapChainForHwnd，3840×2160，FLIP_DISCARD + SCALING_NONE。MaxFrameLatency = 1，排空所有初始令牌。D3DKMT 绑到这块屏。", 1),
         ("BlitRotatedToRtv → Flush", "画一个铺满全屏的三角形，PSMain90 / PSMain270 按像素 1:1 搬运，不缩放。动过的 D3D11 状态全部存下再还原。", 0),
         ("提交", "默认：Present(1, 0)，再等可等待对象（不可被打断）\n"
          "singularity_tearing=1：D3DKMTWaitForVerticalBlankEvent → Present(0, ALLOW_TEARING)；失败就退回 Present(1, 0)", 1),
         ("兜底", "被遮挡（OCCLUDED）→ 把传送门拉回最上层，对 Unity 报 S_OK\n连续 60 帧提交失败 → TeardownSingularityPortal，退回游戏自己的交换链\n"
          "LogFlush 只在出警告时写盘：正常打歌零 I/O", 1),
         ("后备路径", "传送门开起来之前，或显示器是横屏时：影子纹理拷贝 / 解析到真后缓冲，按 scanline、waitable 或 native 节拍提交。", 0)],
    h4b="其它方法",
    r4b=[("GetBuffer(0)", "把影子纹理交给 Unity。", 0),
         ("Present(DXGI_PRESENT_TEST)", "去问传送门，而不是被压在下面的游戏窗口。", 1),
         ("GetDesc", "报回原始描述，Unity 看到的就是它当初要的。", 0),
         ("ResizeBuffers", "切换引起的宽高对调直接忽略；真的改分辨率，就先拆掉传送门，再重建缓冲和影子纹理。", 0),
         ("GetContainingOutput · GetFrameStatistics · GetLastPresentCount", "传送门开起来后由它回答。", 0),
         ("TeardownSingularityPortal", "释放传送门交换链，停掉 ⑤，拆掉 ⑥，RestoreDisplayOrientationOnce。", 0)],
    gap_cd="MaybeLaunchSingularityPortal → CreateThread",
    w5=("⑤ 传送门线程", "纯 Win32，不碰 D3D"),
    r5=[("EnumDisplaySettingsW", "记下竖屏时的显示模式。", 0),
        ("SpawnRestoreWatchdog", "带着可继承的进程句柄启动 ⑦。启动失败就放弃：没有保险绝不转屏。", 0),
        ("InstallUnityShield", "给游戏窗口挂上护盾（⑥）。", 0),
        ("ChangeDisplaySettingsExW", "方向改成 0，宽高对调，等 450 ms 稳定。", 0),
        ("CreateWindowExW", "盖满整块屏、置顶、不抢焦点的弹出窗口；挂一个 1 秒定时器。", 1),
        ("PortalWndProc", "RAISE 或定时器 → EnsurePortalAboveUnity（层级自愈）。按键转发给 Unity。QUIT → 销毁窗口。", 1)],
    w6=("⑥ UnityShieldWndProc", "游戏窗口护盾"),
    r6=[("吞掉", "切换期间的 WM_DISPLAYCHANGE、WM_DPICHANGED，以及宽高对调引发的 WM_SIZE / WINDOWPOS。", 0),
        ("拉起", "游戏窗口被激活、获得焦点或移动时：给传送门发 RAISE。", 1),
        ("还原", "WM_CLOSE / WM_DESTROY → RestoreDisplayOrientationOnce（比较并交换保证只做一次，重试 3 次）。", 0)],
    w7=("⑦ singularity_watchdog.exe", ""),
    r7=[("mainCRTStartup", "独立进程，3.5 KB，不带 CRT。参数：H:<句柄> 或 PID、方向、宽、高、刷新率、设备名。", 0),
        ("等待", "一直等到游戏真正退出。等待本身出错就放弃，不去动还在跑的游戏。", 0),
        ("还原", "然后最多试 5 次：ChangeDisplaySettingsExW 转回竖屏。", 0)],
    gap_e="由 ② ExoAudioInstallAsync 启动，③ ExoAudioEnsureReady 等它就绪",
    w8=("⑧ 音频", "audio_exo.h，自己的工作线程"),
    r8=[("InstallAudioExoThreadProc", "钉住 MMDevApi.dll，全进程只改一次 IMMDevice::Activate（第 3 格）。", 0),
        ("Hooked_MMDevice_Activate", "只管输出设备：把游戏要的 IAudioClient 包一层。", 0),
        ("ExoAudioClient", "Initialize：独占 48 kHz 16-bit PCM，4 ms（3–20），对齐失败自动重试\nraw_shared：RAW 流选项，绕过厂商音效\n"
         "IsFormatSupported：设备接受 16-bit 独占就回答支持", 0),
        ("ExoAudioRenderClient", "GetBuffer：按游戏原格式给一块中转缓冲\nReleaseBuffer：SSE2 把 Float32 / Int32 / Int24 转成 Int16；挂 MMCSS “Pro Audio”", 0)],
    w9=("v5.3 · 2026-12-09", "最后一次更新改了什么"),
    r9=["默认节拍：singularity_tearing 1 → 0，JIT 延迟关掉。改成 Present(1, 0) + 可等待对象，MaxFrameLatency = 1。",
        "等待不再可被打断；初始的可等待令牌全部排空。",
        "层级自愈：护盾和 1 秒定时器发现游戏窗口跑到传送门上面，就把传送门拉回来。",
        "Present(DXGI_PRESENT_TEST) 改问传送门。",
        "提交失败：撕裂模式退回 Present(1, 0)；被遮挡就拉起传送门；连续失败 60 帧交还游戏的交换链。",
        "LogFlush：警告立刻落盘，正常游玩一个字都不写。"],
    w10=("共用小工具", ""),
    r10="RestoreDisplayOrientationOnce · EnsurePortalAboveUnity · AuditDesktopOverlaps · DetectMonitorRefreshPeriodUs · "
        "RefreshKmtMonitorBinding · CloseKmtAdapter · HighPrecisionDelayUs · CheckTearingSupport · CreateShadowTextureAndSrv · "
        "RebuildCachedBackRtv · ToFlipCompatibleFormat · LogWindowGeometry · LogRaw / LogFlush · "
        "零 CRT 的 memset / memcpy / new / delete",
    qr=("主播的铁碗", "爱发电扫码投喂"),
)

NAME_PX, DESC_PX, NAME_LH, DESC_LH = 14, 12, 18, 17


def fn_card(d, x, y, w, name, desc, v53=False, num=None, fill=RAIL, measure=False, min_h=0):
    left = x + 12 + (32 if num is not None else 0)
    inner = x + w - 12 - left
    name_lines = wrap(name, NAME_PX, inner - (46 if v53 else 0))
    rows = []
    paras = desc.split("\n") if desc else []
    for p in paras:
        bullet = len(paras) > 1
        for i, s in enumerate(wrap(p, DESC_PX, inner - (12 if bullet else 0))):
            rows.append((bullet, i == 0, s))
    h = max(10 + NAME_LH * len(name_lines) + 4 + DESC_LH * len(rows) + 8, min_h)
    if measure:
        return h
    bevel(d, x, y, w, h, fill)
    if num is not None:
        badge(d, x + 10, y + 8, str(num))
    for i, s in enumerate(name_lines):
        d.text(left, y + 24 + i * NAME_LH, s, NAME_PX, INK, 700)
    if v53:
        sticker(d, x + w - 50, y + 7)
    ty = y + 10 + NAME_LH * len(name_lines) + 4
    for k, (bullet, first, s) in enumerate(rows):
        if bullet and first:
            d.rect(left + 1, ty + k * DESC_LH + 6, 4, 4, ORCHID)
        d.text(left + (12 if bullet else 0), ty + k * DESC_LH + 12, s, DESC_PX, TEXT)
    return h


def stack(d, x, y, w, rows, measure=False, numbered=False, gap=8):
    total = 0
    for i, (name, desc, v) in enumerate(rows):
        h = fn_card(d, x, y + total, w, name, desc, bool(v), (i + 1) if numbered else None, measure=measure)
        total += h + gap
    return total - gap


def win_with_stack(d, x, y, w, title, rows, h=None, numbered=False):
    inner_h = stack(d, 0, 0, w - 38, rows, measure=True, numbered=numbered)
    need = inner_h + 28 + WIN_CHROME
    if h is None:
        return need
    bx, by, bw, bh = window(d, x, y, w, h, title[0], title[1])
    stack(d, bx + 14, by + 14, bw - 28, rows, numbered=numbered)
    return h


def chain(d, x, y, w, rows, out=None, measure=False):
    """Cards side by side with arrows; optional purple result chip at the end."""
    n = len(rows) + (1 if out else 0)
    aw = 34
    cw = (w - aw * (n - 1)) / n
    hs = [fn_card(d, 0, 0, cw, *r[:2], bool(r[2]), measure=True) for r in rows]
    if out:
        hs.append(fn_card(d, 0, 0, cw, out[0], out[1], measure=True))
    h = max(hs)
    if measure:
        return h
    cx = x
    for i, r in enumerate(rows):
        fn_card(d, cx, y, cw, r[0], r[1], bool(r[2]), min_h=h)
        cx += cw
        if i < n - 1:
            arrow_r(d, cx + 4, cx + aw - 2, y + h / 2)
        cx += aw
    if out:
        bevel(d, cx, y, cw, h, INK, PAPER, BEV_DARK)
        d.text(cx + 12, y + 24, out[0], NAME_PX, PAPER, 700)
        for i, s in enumerate(wrap(out[1], DESC_PX, cw - 24)):
            d.text(cx + 12, y + 46 + i * DESC_LH, s, DESC_PX, "#e6dcff")
    return h


def gap_arrow(d, x, y, label, h=48):
    arrow_d(d, x, y + 6, y + h - 4)
    d.text(x + 16, y + h / 2 + 5, label, 12, MUTED)


def draw(lang):
    t = L[lang]
    d = Doc(W, 4000)  # height fixed at the end
    body = []  # draw into a temporary list, then add the desktop underneath
    d.o, saved = body, d.o

    y = 108
    # row A: ① and ②
    wa, wb = 590, 580
    ha = max(win_with_stack(d, 0, 0, wa, t["w1"], t["r1"]), win_with_stack(d, 0, 0, wb, t["w2"], t["r2"]))
    win_with_stack(d, 30, y, wa, t["w1"], t["r1"], ha)
    win_with_stack(d, W - 30 - wb, y, wb, t["w2"], t["r2"], ha)
    arrow_r(d, 30 + wa + 8, W - 30 - wb - 4, y + 70)
    y += ha
    gap_arrow(d, 330, y, t["gap_ab"])
    y += 48

    # row B: ③
    ch = chain(d, 0, 0, W - 60 - 38, t["r3"], t["r3_out"], measure=True)
    hb = ch + 28 + 56
    bx, by, bw, bh = window(d, 30, y, W - 60, hb, *t["w3"])
    chain(d, bx + 14, by + 14, bw - 28, t["r3"], t["r3_out"])
    y += hb
    gap_arrow(d, W - 330, y, t["gap_bc"])
    y += 48

    # row C: ④ with two columns
    colA, colB = 700, W - 60 - 38 - 700 - 24
    hA = 24 + stack(d, 0, 0, colA, t["r4a"], measure=True, numbered=True)
    hB = 24 + stack(d, 0, 0, colB, t["r4b"], measure=True)
    hc = max(hA, hB) + 28 + 56
    bx, by, bw, bh = window(d, 30, y, W - 60, hc, *t["w4"])
    d.text(bx + 14, by + 26, t["h4a"], 14, MUTED, 700)
    stack(d, bx + 14, by + 38, colA, t["r4a"], numbered=True)
    d.text(bx + 14 + colA + 24, by + 26, t["h4b"], 14, MUTED, 700)
    stack(d, bx + 14 + colA + 24, by + 38, colB, t["r4b"])
    y += hc
    gap_arrow(d, 260, y, t["gap_cd"])
    y += 48

    # row D: ⑤ ⑥ ⑦
    w5, w6 = 470, 340
    w7 = W - 60 - w5 - w6 - 2 * 40
    hd = max(win_with_stack(d, 0, 0, w5, t["w5"], t["r5"]),
             win_with_stack(d, 0, 0, w6, t["w6"], t["r6"]),
             win_with_stack(d, 0, 0, w7, t["w7"], t["r7"]))
    x5, x6 = 30, 30 + w5 + 40
    x7 = x6 + w6 + 40
    win_with_stack(d, x5, y, w5, t["w5"], t["r5"], hd)
    win_with_stack(d, x6, y, w6, t["w6"], t["r6"], hd)
    win_with_stack(d, x7, y, w7, t["w7"], t["r7"], hd)
    arrow_r(d, x5 + w5 + 6, x6 - 2, y + 150)
    arrow_r(d, x6 + w6 + 6, x7 - 2, y + 150)
    y += hd
    gap_arrow(d, W / 2, y, t["gap_e"])
    y += 48

    # row E: ⑧
    ch = chain(d, 0, 0, W - 60 - 38, t["r8"], measure=True)
    he = ch + 28 + 56
    bx, by, bw, bh = window(d, 30, y, W - 60, he, *t["w8"], icon="speaker")
    chain(d, bx + 14, by + 14, bw - 28, t["r8"])
    y += he + 30

    # row F: v5.3 notes + helpers + afdian
    qw, qh = qr_window(d, 0, 0, *t["qr"], measure=True)
    wn = 640
    wh = W - 60 - wn - qw - 2 * 24
    note_lines = [wrap(s, 12, wn - 96) for s in t["r9"]]
    hn = 14 + sum(len(ls) * 17 + 8 for ls in note_lines) + 10 + WIN_CHROME
    help_lines = wrap(t["r10"], 12, wh - 38)
    hh = 14 + len(help_lines) * 17 + 10 + WIN_CHROME
    hf = max(hn, hh, qh)
    bx, by, bw, bh = window(d, 30, y, wn, hf, *t["w9"], icon="star")
    ty = by + 14
    for ls in note_lines:
        sticker(d, bx + 12, ty - 2, "v5.3")
        for k, s in enumerate(ls):
            d.text(bx + 64, ty + 12 + k * 17, s, 12, TEXT)
        ty += len(ls) * 17 + 8
    bx, by, bw, bh = window(d, 30 + wn + 24, y, wh, hf, *t["w10"], active=False, icon="gear")
    for k, s in enumerate(help_lines):
        d.text(bx + 14, by + 26 + k * 17, s, 12, TEXT)
    qr_window(d, W - 30 - qw, y, *t["qr"])
    y += hf

    d.h = y + 34
    d.o = saved
    desktop(d, clouds=((900, 10, 5), (1120, 60, 3), (40, d.h - 120, 4), (700, d.h - 90, 3)),
            sparkles=((1220, 40), (860, 90), (640, d.h - 70)))
    title_block(d, t["head"], t["sub"])
    d.o.extend(body)
    return d.save(os.path.join(HERE, f"functions-{lang}.svg")), d.h


if __name__ == "__main__":
    for lang in L:
        print(lang, *draw(lang))
