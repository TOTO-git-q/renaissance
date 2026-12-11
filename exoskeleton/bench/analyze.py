"""Recompute every number in the EXOSKELETON README from PresentMon 2.6 captures.

    python analyze.py                       # captures/ + baseline/ -> RESULTS.md + ../docs/latency-*.svg
    python analyze.py --baseline-raw DIR    # first rebuild baseline/ from the raw stock-session CSVs

Writes RESULTS.md, RESULTS.zh-CN.md and results.json.
PresentMon columns used (v1 metrics): PresentMode, Dropped, msUntilDisplayed, msBetweenDisplayChange,
TimeInSeconds. Percentiles are nearest-rank over frames that reached the screen (msUntilDisplayed present).
Standard library only.
"""
import argparse, csv, glob, json, math, os
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
CAPTURES = os.path.join(HERE, "captures")
BASELINE = os.path.join(HERE, "baseline")
DOCS = os.path.join(HERE, "..", "docs")
BIN = 0.01  # ms, histogram resolution for the pooled stock baseline


def read_capture(path):
    modes, until, gaps = Counter(), [], []
    frames = dropped = 0
    t_min = t_max = None
    with open(path, encoding="utf-8-sig", errors="replace", newline="") as fh:
        for row in csv.DictReader(fh):
            frames += 1
            modes[row.get("PresentMode", "?")] += 1
            if row.get("Dropped") == "1":
                dropped += 1
            t = _num(row.get("TimeInSeconds"))
            if t is not None:
                t_min = t if t_min is None else min(t_min, t)
                t_max = t if t_max is None else max(t_max, t)
            u = _num(row.get("msUntilDisplayed"))
            if u is not None and u >= 0:
                until.append(u)
            g = _num(row.get("msBetweenDisplayChange"))
            if g is not None and g > 0:
                gaps.append(g)
    return dict(frames=frames, dropped=dropped, modes=modes, until=sorted(until), gaps=gaps,
                seconds=(t_max - t_min) if t_min is not None else 0.0)


def _num(v):
    try:
        x = float(v)
        return x if math.isfinite(x) else None
    except (TypeError, ValueError):
        return None


def nearest_rank(sorted_vals, p):
    if not sorted_vals:
        return float("nan")
    return sorted_vals[max(0, math.ceil(p / 100 * len(sorted_vals)) - 1)]


def hist_rank(hist, total, p):
    target = max(1, math.ceil(p / 100 * total))
    seen = 0
    for k in sorted(hist):
        seen += hist[k]
        if seen >= target:
            return k * BIN
    return float("nan")


def rebuild_baseline(raw_dir):
    os.makedirs(BASELINE, exist_ok=True)
    hist, rows = Counter(), []
    for path in sorted(glob.glob(os.path.join(raw_dir, "*.csv"))):
        c = read_capture(path)
        if not c["frames"]:
            continue
        for u in c["until"]:
            hist[int(round(u / BIN))] += 1
        rows.append(dict(session=os.path.basename(path), frames=c["frames"], minutes=round(c["seconds"] / 60, 2),
                         composed_copy_gdi=c["modes"].get("Composed: Copy with GPU GDI", 0),
                         dropped=c["dropped"], displayed=len(c["until"]),
                         until_p50=round(nearest_rank(c["until"], 50), 2), until_p99=round(nearest_rank(c["until"], 99), 2),
                         holds_over_25ms=sum(1 for g in c["gaps"] if g > 25),
                         short_under_12ms=sum(1 for g in c["gaps"] if g < 12)))
    with open(os.path.join(BASELINE, "sessions.csv"), "w", newline="", encoding="utf-8") as fh:
        w = csv.DictWriter(fh, fieldnames=list(rows[0].keys()))
        w.writeheader()
        w.writerows(rows)
    with open(os.path.join(BASELINE, "until_displayed_hist.csv"), "w", newline="", encoding="utf-8") as fh:
        fh.write("ms_bin_0p01,frames\n")
        for k in sorted(hist):
            fh.write(f"{k * BIN:.2f},{hist[k]}\n")
    print(f"baseline rebuilt from {len(rows)} sessions")


def load_baseline():
    with open(os.path.join(BASELINE, "sessions.csv"), encoding="utf-8") as fh:
        sessions = list(csv.DictReader(fh))
    hist = Counter()
    with open(os.path.join(BASELINE, "until_displayed_hist.csv"), encoding="utf-8") as fh:
        next(fh)
        for line in fh:
            ms, n = line.strip().split(",")
            hist[int(round(float(ms) / BIN))] = int(n)
    total = sum(hist.values())
    frames = sum(int(s["frames"]) for s in sessions)
    return dict(
        label="Stock: Unity BitBlt swap chain, DWM composes", label_zh=STOCK_ZH,
        short="Stock (BitBlt + DWM copy)", sessions=len(sessions), frames=frames,
        minutes=sum(float(s["minutes"]) for s in sessions),
        mode="Composed: Copy with GPU GDI",
        mode_share=sum(int(s["composed_copy_gdi"]) for s in sessions) / frames,
        dropped=sum(int(s["dropped"]) for s in sessions),
        holds=sum(int(s["holds_over_25ms"]) for s in sessions),
        p50=hist_rank(hist, total, 50), p95=hist_rank(hist, total, 95), p99=hist_rank(hist, total, 99),
        max=max(hist) * BIN)


def summarize(name, label, label_zh, short):
    c = read_capture(os.path.join(CAPTURES, name))
    mode, n_mode = c["modes"].most_common(1)[0]
    return dict(label=label, label_zh=label_zh, short=short, file=name, frames=c["frames"], minutes=c["seconds"] / 60, mode=mode,
                mode_share=n_mode / c["frames"], dropped=c["dropped"],
                holds=sum(1 for g in c["gaps"] if g > 25),
                p50=nearest_rank(c["until"], 50), p95=nearest_rank(c["until"], 95),
                p99=nearest_rank(c["until"], 99), max=c["until"][-1])


# (capture, English label, Chinese label, chart label)
GAME = [
    ("game_flipmodel_only.csv",
     "Flip-model upgrade (v1.0), DWM still composes",
     "只升级翻转模型（v1.0），DWM 仍在合成",
     "Flip-model upgrade"),
    ("game_prerotate270_run1.csv",
     "Flip model + SetRotation(270) pre-rotation (v2.0), run 1",
     "翻转模型 + SetRotation(270) 预旋转（v2.0），第 1 次",
     "+ pre-rotation 270°, run 1"),
    ("game_prerotate270_run2.csv",
     "Flip model + SetRotation(270) pre-rotation (v2.0.1), run 2",
     "翻转模型 + SetRotation(270) 预旋转（v2.0.1），第 2 次",
     "+ pre-rotation 270°, run 2"),
    ("game_prerotate_vblank_tearing_v3.0.csv",
     "Pre-rotation + D3DKMT vblank lock + tearing present (v3.0)",
     "预旋转 + D3DKMT 锁 vblank + 撕裂提交（v3.0）",
     "+ vblank lock + tearing (v3.0)"),
    ("game_singularity_v4.1_tearing.csv",
     "EXOSKELETON Singularity portal (v4.1, tearing present)",
     "EXOSKELETON 传送门（v4.1，撕裂提交）",
     "EXOSKELETON portal (v4.1)"),
]
PROBE = [
    ("probe_portrait_exclusive_fullscreen.csv",
     "Portrait (rotated 270°), exclusive fullscreen, vsync",
     "竖屏（旋转 270°），独占全屏，垂直同步",
     "Portrait, exclusive fullscreen"),
    ("probe_landscape_window_not_covering.csv",
     "Native landscape, borderless flip + tearing, window 1280×720 (no DPI awareness)",
     "原生横屏，无边框翻转 + 撕裂，窗口只有 1280×720（没声明 DPI 感知）",
     "Landscape, window not covering"),
    ("probe_landscape_borderless_flip_tearing.csv",
     "Native landscape, borderless flip + tearing, full screen",
     "原生横屏，无边框翻转 + 撕裂，盖满全屏",
     "Landscape, borderless flip + tearing"),
    ("probe_landscape_exclusive_fullscreen.csv",
     "Native landscape, exclusive fullscreen, vsync",
     "原生横屏，独占全屏，垂直同步",
     "Landscape, exclusive fullscreen"),
]
STOCK_ZH = "原版：Unity BitBlt 交换链，DWM 合成"


def fmt_row(r, zh=False, with_sessions=False):
    frames = f"{r['frames']:,}"
    if zh:
        span = f"{r['minutes'] / 60:.1f} 小时" if r["minutes"] >= 60 else f"{r['minutes'] * 60:.0f} 秒"
        if with_sessions:
            span += f"，{r['sessions']} 局"
    else:
        span = f"{r['minutes'] / 60:.1f} h" if r["minutes"] >= 60 else f"{r['minutes'] * 60:.0f} s"
        if with_sessions:
            span += f", {r['sessions']} sessions"
    per_min = r["dropped"] / r["minutes"] if r["minutes"] else 0
    open_, close = ("（", "）") if zh else (" (", ")")
    rate = f"{per_min:.1f}/分钟" if zh else f"{per_min:.1f}/min"
    label = r["label_zh"] if zh else r["label"]
    return (f"| {label} | {frames}{open_}{span}{close} | {r['mode_share'] * 100:.1f}% {r['mode']} | "
            f"**{r['p50']:.2f}** | {r['p95']:.2f} | {r['p99']:.2f} | {r['max']:.2f} | "
            f"{r['dropped']:,}{open_}{rate}{close} |")


def write_results(base, game, probe):
    text = {
        False: dict(file="RESULTS.md", title="# Measured results",
                    intro="Generated by `analyze.py`. Latency = PresentMon `msUntilDisplayed` "
                          "(the game's Present call to the frame reaching the screen), nearest-rank percentiles.",
                    game="## Game (Unity 2018.4 title, real play)",
                    probe="## Probe (minimal D3D11 app, same monitor; source in probe/)",
                    head="| Path | Frames | Present mode | p50 ms | p95 ms | p99 ms | max ms | Dropped |"),
        True: dict(file="RESULTS.zh-CN.md", title="# 实测结果",
                   intro="由 `analyze.py` 生成。延迟 = PresentMon `msUntilDisplayed`"
                         "（游戏调用 Present 到这一帧上屏），最近秩百分位。",
                   game="## 游戏（Unity 2018.4，真实游玩）",
                   probe="## 探针（最小 D3D11 程序，同一台显示器；源码在 probe/）",
                   head="| 出图路径 | 帧数 | 出图模式 | p50 ms | p95 ms | p99 ms | 最大 ms | 丢帧 |"),
    }
    for zh, t in text.items():
        head = t["head"] + "\n|---|---|---|---|---|---|---|---|"
        lines = [t["title"], "", t["intro"], "", t["game"], "", head, fmt_row(base, zh, True)]
        lines += [fmt_row(r, zh) for r in game]
        lines += ["", t["probe"], "", head] + [fmt_row(r, zh) for r in probe]
        with open(os.path.join(HERE, t["file"]), "w", encoding="utf-8", newline="\n") as fh:
            fh.write("\n".join(lines) + "\n")
    with open(os.path.join(HERE, "results.json"), "w", encoding="utf-8", newline="\n") as fh:
        json.dump(dict(stock=base, game=game, probe=probe), fh, indent=2, default=float, ensure_ascii=False)


THEMES = {
    "light": dict(text="#191919", muted="#666666", grid="#e3e3e3", context="#8a8a8a", accent="#257de0"),
    "dark": dict(text="#efefef", muted="#9c9c9c", grid="#30363d", context="#6e6e6e", accent="#338ced"),
}


def write_chart(rows, theme):
    t = THEMES[theme]
    W, left, right, top, row_h, group_h = 960, 300, 150, 54, 56, 30
    plot_w = W - left - right
    H = top + sum(group_h if "group" in r else row_h for r in rows) + 30
    xmax = 80.0
    X = lambda ms: left + plot_w * min(ms, xmax) / xmax
    font = "font-family=\"Segoe UI, -apple-system, Helvetica, Arial, sans-serif\""
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" {font}>',
           f'<text x="{left}" y="22" font-size="15" font-weight="600" fill="{t["text"]}">'
           "Present → on screen, median (bar) and 99th percentile (whisker)</text>",
           f'<text x="{left}" y="40" font-size="12" fill="{t["muted"]}">PresentMon 2.6 · Lenovo YOGA Pro 16 IAH10 · '
           "RTX 5060 Laptop GPU · 4K 60 Hz portrait · 1 frame = 16.7 ms</text>"]
    for ms, label in ((0, "0"), (1000 / 60, "1 frame"), (2000 / 60, "2 frames"), (3000 / 60, "3 frames"),
                      (4000 / 60, "4 frames")):
        x = X(ms)
        out.append(f'<line x1="{x:.1f}" y1="{top}" x2="{x:.1f}" y2="{H - 24}" stroke="{t["grid"]}" stroke-width="1"/>')
        out.append(f'<text x="{x:.1f}" y="{H - 8}" font-size="11" text-anchor="middle" fill="{t["muted"]}">{label}</text>')
    y = top
    for r in rows:
        if "group" in r:
            out.append(f'<text x="16" y="{y + 20}" font-size="12" font-weight="600" fill="{t["muted"]}">{r["group"]}</text>')
            out.append(f'<line x1="16" y1="{y + 26}" x2="{W - 16}" y2="{y + 26}" stroke="{t["grid"]}" stroke-width="1"/>')
            y += group_h
            continue
        yy = y + 10
        color = t["accent"] if r.get("accent") else t["context"]
        weight = "600" if r.get("accent") else "400"
        out.append(f'<text x="{left - 14}" y="{yy + 13}" font-size="13" font-weight="{weight}" text-anchor="end" '
                   f'fill="{t["text"]}">{r["short"]}</text>')
        out.append(f'<text x="{left - 14}" y="{yy + 30}" font-size="11" text-anchor="end" fill="{t["muted"]}">'
                   f'{r["mode"]}</text>')
        x0, x50, x99 = X(0), X(r["p50"]), X(r["p99"])
        bw = max(x50 - x0, 4)
        out.append(f'<line x1="{x0 + bw:.1f}" y1="{yy + 11}" x2="{x99:.1f}" y2="{yy + 11}" stroke="{color}" stroke-width="2"/>')
        out.append(f'<line x1="{x99:.1f}" y1="{yy + 4}" x2="{x99:.1f}" y2="{yy + 18}" stroke="{color}" stroke-width="2"/>')
        out.append(f'<path d="M{x0:.1f},{yy} h{bw - 4:.1f} a4,4 0 0 1 4,4 v14 a4,4 0 0 1 -4,4 h-{bw - 4:.1f} z" fill="{color}"/>')
        out.append(f'<text x="{max(x99, x0 + bw) + 10:.1f}" y="{yy + 16}" font-size="13" font-weight="{weight}" '
                   f'fill="{t["text"]}">{r["p50"]:.2f} ms<tspan fill="{t["muted"]}" font-weight="400" font-size="11">'
                   f'  p99 {r["p99"]:.1f}</tspan></text>')
        y += row_h
    out.append("</svg>")
    os.makedirs(DOCS, exist_ok=True)
    with open(os.path.join(DOCS, f"latency-{theme}.svg"), "w", encoding="utf-8", newline="\n") as fh:
        fh.write("\n".join(out) + "\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline-raw", help="folder with the raw stock-session PresentMon CSVs")
    a = ap.parse_args()
    if a.baseline_raw:
        rebuild_baseline(a.baseline_raw)
    base = load_baseline()
    game = [summarize(*g) for g in GAME]
    probe = [summarize(*p) for p in PROBE]
    write_results(base, game, probe)
    pick = lambda r: dict(short=r["short"], mode=r["mode"], p50=r["p50"], p99=r["p99"],
                          accent=r["file"].startswith("game_singularity") if "file" in r else False)
    chart = ([dict(group="Sinmai.exe · real play"), pick(base)] + [pick(r) for r in game]
             + [dict(group="Minimal D3D11 probe · same monitor")] + [pick(r) for r in probe])
    for theme in THEMES:
        write_chart(chart, theme)
    with open(os.path.join(HERE, "RESULTS.md"), encoding="utf-8") as fh:
        print(fh.read())


if __name__ == "__main__":
    main()
