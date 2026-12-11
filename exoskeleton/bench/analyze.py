"""Recompute every number in the EXOSKELETON README from PresentMon 2.6 captures.

    python analyze.py                       # captures/ + baseline/ -> RESULTS.md + ../docs/latency-*.svg
    python analyze.py --baseline-raw DIR    # first rebuild baseline/ from the raw stock-session CSVs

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
        label="Stock: Unity BitBlt swap chain, DWM composes", sessions=len(sessions), frames=frames,
        minutes=sum(float(s["minutes"]) for s in sessions),
        mode="Composed: Copy with GPU GDI",
        mode_share=sum(int(s["composed_copy_gdi"]) for s in sessions) / frames,
        dropped=sum(int(s["dropped"]) for s in sessions),
        holds=sum(int(s["holds_over_25ms"]) for s in sessions),
        p50=hist_rank(hist, total, 50), p95=hist_rank(hist, total, 95), p99=hist_rank(hist, total, 99),
        max=max(hist) * BIN)


def summarize(name, label):
    c = read_capture(os.path.join(CAPTURES, name))
    mode, n_mode = c["modes"].most_common(1)[0]
    return dict(label=label, file=name, frames=c["frames"], minutes=c["seconds"] / 60, mode=mode,
                mode_share=n_mode / c["frames"], dropped=c["dropped"],
                holds=sum(1 for g in c["gaps"] if g > 25),
                p50=nearest_rank(c["until"], 50), p95=nearest_rank(c["until"], 95),
                p99=nearest_rank(c["until"], 99), max=c["until"][-1])


GAME = [
    ("game_flipmodel_only.csv", "Flip-model upgrade only, DWM still composes"),
    ("game_singularity_v4.1_tearing.csv", "EXOSKELETON Singularity portal (v4.1, tearing present)"),
]
PROBE = [
    ("probe_portrait_exclusive_fullscreen.csv", "Portrait (rotated 270°), exclusive fullscreen, vsync"),
    ("probe_landscape_borderless_flip_tearing.csv", "Native landscape, borderless flip, tearing present"),
    ("probe_landscape_exclusive_fullscreen.csv", "Native landscape, exclusive fullscreen, vsync"),
]


def fmt_row(r, with_sessions=False):
    frames = f"{r['frames']:,}"
    span = f"{r['minutes'] / 60:.1f} h" if r["minutes"] >= 60 else f"{r['minutes'] * 60:.0f} s"
    if with_sessions:
        span += f", {r['sessions']} sessions"
    per_min = r["dropped"] / r["minutes"] if r["minutes"] else 0
    return (f"| {r['label']} | {frames} ({span}) | {r['mode_share'] * 100:.1f}% {r['mode']} | "
            f"**{r['p50']:.2f}** | {r['p99']:.2f} | {r['max']:.2f} | {r['dropped']:,} ({per_min:.1f}/min) |")


def write_results(base, game, probe):
    head = ("| Path | Frames | Present mode | p50 ms | p99 ms | max ms | Dropped |\n"
            "|---|---|---|---|---|---|---|")
    lines = ["# Measured results", "",
             "Generated by `analyze.py`. Latency = PresentMon `msUntilDisplayed` "
             "(the game's Present call to the frame reaching the screen), nearest-rank percentiles.", "",
             "## Game (Unity 2018.4 title, real play)", "", head, fmt_row(base, True)] + [fmt_row(r) for r in game]
    lines += ["", "## Probe (minimal D3D11 app, same monitor; source in probe/)", "", head] + [fmt_row(r) for r in probe]
    with open(os.path.join(HERE, "RESULTS.md"), "w", encoding="utf-8", newline="\n") as fh:
        fh.write("\n".join(lines) + "\n")
    with open(os.path.join(HERE, "results.json"), "w", encoding="utf-8", newline="\n") as fh:
        json.dump(dict(stock=base, game=game, probe=probe), fh, indent=2, default=float)


THEMES = {
    "light": dict(text="#191919", muted="#666666", grid="#e3e3e3", context="#8a8a8a", accent="#257de0"),
    "dark": dict(text="#efefef", muted="#9c9c9c", grid="#30363d", context="#6e6e6e", accent="#338ced"),
}


def write_chart(rows, theme):
    t = THEMES[theme]
    W, left, right, top, row_h = 960, 300, 150, 54, 64
    plot_w = W - left - right
    H = top + row_h * len(rows) + 36
    xmax = 60.0
    X = lambda ms: left + plot_w * min(ms, xmax) / xmax
    font = "font-family=\"Segoe UI, -apple-system, Helvetica, Arial, sans-serif\""
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" {font}>',
           f'<text x="{left}" y="22" font-size="15" font-weight="600" fill="{t["text"]}">'
           "Present → on screen, median (bar) and 99th percentile (whisker)</text>",
           f'<text x="{left}" y="40" font-size="12" fill="{t["muted"]}">PresentMon 2.6 · 4K 60 Hz portrait monitor · '
           "RTX 5060 Laptop GPU · at 60 Hz, 1 frame = 16.7 ms</text>"]
    for ms, label in ((0, "0"), (1000 / 60, "1 frame"), (2000 / 60, "2 frames"), (3000 / 60, "3 frames")):
        x = X(ms)
        out.append(f'<line x1="{x:.1f}" y1="{top}" x2="{x:.1f}" y2="{H - 26}" stroke="{t["grid"]}" stroke-width="1"/>')
        out.append(f'<text x="{x:.1f}" y="{H - 10}" font-size="11" text-anchor="middle" fill="{t["muted"]}">{label}</text>')
    for i, r in enumerate(rows):
        y = top + i * row_h + 14
        color = t["accent"] if r.get("accent") else t["context"]
        weight = "600" if r.get("accent") else "400"
        out.append(f'<text x="{left - 14}" y="{y + 13}" font-size="13" font-weight="{weight}" text-anchor="end" '
                   f'fill="{t["text"]}">{r["short"]}</text>')
        out.append(f'<text x="{left - 14}" y="{y + 30}" font-size="11" text-anchor="end" fill="{t["muted"]}">'
                   f'{r["mode"]}</text>')
        x0, x50, x99 = X(0), X(r["p50"]), X(r["p99"])
        bw = max(x50 - x0, 4)
        out.append(f'<line x1="{x0 + bw:.1f}" y1="{y + 11}" x2="{x99:.1f}" y2="{y + 11}" stroke="{color}" stroke-width="2"/>')
        out.append(f'<line x1="{x99:.1f}" y1="{y + 4}" x2="{x99:.1f}" y2="{y + 18}" stroke="{color}" stroke-width="2"/>')
        out.append(f'<path d="M{x0:.1f},{y} h{bw - 4:.1f} a4,4 0 0 1 4,4 v14 a4,4 0 0 1 -4,4 h-{bw - 4:.1f} z" fill="{color}"/>')
        out.append(f'<text x="{max(x99, x0 + bw) + 10:.1f}" y="{y + 16}" font-size="13" font-weight="{weight}" '
                   f'fill="{t["text"]}">{r["p50"]:.2f} ms<tspan fill="{t["muted"]}" font-weight="400" font-size="11">'
                   f'  p99 {r["p99"]:.1f}</tspan></text>')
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
    game = [summarize(f, label) for f, label in GAME]
    probe = [summarize(f, label) for f, label in PROBE]
    write_results(base, game, probe)
    chart = [dict(short="Stock (BitBlt + DWM copy)", mode=base["mode"], p50=base["p50"], p99=base["p99"]),
             dict(short="Flip-model upgrade only", mode=game[0]["mode"], p50=game[0]["p50"], p99=game[0]["p99"]),
             dict(short="EXOSKELETON Singularity", mode=game[1]["mode"], p50=game[1]["p50"], p99=game[1]["p99"],
                  accent=True)]
    for theme in THEMES:
        write_chart(chart, theme)
    with open(os.path.join(HERE, "RESULTS.md"), encoding="utf-8") as fh:
        print(fh.read())


if __name__ == "__main__":
    main()
