#!/usr/bin/env python3
"""Deterministically generate SVG and 300-DPI PNG charts from Benchmark CSVs."""

import csv
import math
import os
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RESULTS = ROOT / "results"
CHARTS = RESULTS / "charts"

PALETTE = {
    "blue": "#2563eb",
    "red": "#dc2626",
    "green": "#16a34a",
    "amber": "#d97706",
    "purple": "#7c3aed",
    "slate": "#475569",
    "grid": "#e2e8f0",
    "text": "#0f172a",
    "muted": "#475569",
    "bg": "#ffffff",
}


def mean_std(vals):
    m = sum(vals) / len(vals)
    s = math.sqrt(sum((x - m) ** 2 for x in vals) / len(vals))
    return m, s


def read_csv(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f))


def svg_header(width, height, title):
    return [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
        f'viewBox="0 0 {width} {height}" font-family="system-ui, -apple-system, sans-serif">',
        f'  <rect width="{width}" height="{height}" fill="{PALETTE["bg"]}"/>',
        f'  <text x="{width / 2}" y="26" text-anchor="middle" font-size="15" '
        f'font-weight="600" fill="{PALETTE["text"]}">{title}</text>',
    ]


def draw_svg_chart(
    out_path,
    title,
    y_label,
    groups,
    series,
    y_max,
    y_ticks,
    threshold=None,
    width=760,
    height=420,
):
    pad_l, pad_r, pad_t, pad_b = 72, 24, 68, 76
    plot_w = width - pad_l - pad_r
    plot_h = height - pad_t - pad_b

    def y_pos(v):
        return pad_t + plot_h - (v / y_max) * plot_h

    lines = svg_header(width, height, title)

    lx = pad_l
    for name, color in series:
        lines.append(f'  <rect x="{lx}" y="40" width="12" height="12" rx="2" fill="{color}"/>')
        lines.append(f'  <text x="{lx + 16}" y="50" font-size="11" fill="{PALETTE["muted"]}">{name}</text>')
        lx += max(110, len(name) * 7 + 30)

    for tick in y_ticks:
        ty = y_pos(tick)
        lines.append(
            f'  <line x1="{pad_l}" y1="{ty:.1f}" x2="{width - pad_r}" y2="{ty:.1f}" '
            f'stroke="{PALETTE["grid"]}" stroke-dasharray="4,3"/>'
        )
        lines.append(f'  <text x="{pad_l - 8}" y="{ty + 4:.1f}" text-anchor="end" font-size="11" fill="{PALETTE["muted"]}">{tick}</text>')

    lines.append(f'  <line x1="{pad_l}" y1="{pad_t}" x2="{pad_l}" y2="{pad_t + plot_h}" stroke="{PALETTE["text"]}" stroke-width="1.2"/>')
    lines.append(f'  <line x1="{pad_l}" y1="{pad_t + plot_h}" x2="{width - pad_r}" y2="{pad_t + plot_h}" stroke="{PALETTE["text"]}" stroke-width="1.2"/>')
    lines.append(f'  <text x="18" y="{pad_t + plot_h / 2}" text-anchor="middle" transform="rotate(-90 18 {pad_t + plot_h / 2})" font-size="12" fill="{PALETTE["text"]}">{y_label}</text>')

    if threshold is not None:
        t_val, t_label = threshold
        ty = y_pos(t_val)
        lines.append(f'  <line x1="{pad_l}" y1="{ty:.1f}" x2="{width - pad_r}" y2="{ty:.1f}" stroke="{PALETTE["red"]}" stroke-width="1.5" stroke-dasharray="6,4"/>')
        lines.append(f'  <text x="{width - pad_r - 4}" y="{ty - 5:.1f}" text-anchor="end" font-size="11" font-weight="600" fill="{PALETTE["red"]}">{t_label}</text>')

    gw = plot_w / len(groups)
    bw = min(38, (gw * 0.74) / len(series))
    gap = 4
    total_bw = len(series) * bw + (len(series) - 1) * gap

    for gi, (g_label, g_vals) in enumerate(groups):
        gx = pad_l + gi * gw + gw / 2
        for si, (_, color) in enumerate(series):
            val, err = g_vals[si]
            if val is None:
                continue
            bx = gx - total_bw / 2 + si * (bw + gap)
            by = y_pos(val)
            bh = max(1.5, pad_t + plot_h - by)
            lines.append(f'  <rect x="{bx:.1f}" y="{by:.1f}" width="{bw:.1f}" height="{bh:.1f}" rx="2" fill="{color}"/>')
            if err and err > 0:
                top_y = y_pos(min(y_max * 0.98, val + err))
                bot_y = y_pos(max(0.0, val - err))
                cx = bx + bw / 2
                lines.append(f'  <line x1="{cx:.1f}" y1="{top_y:.1f}" x2="{cx:.1f}" y2="{bot_y:.1f}" stroke="{PALETTE["text"]}" stroke-width="1.2"/>')
                lines.append(f'  <line x1="{cx - 4:.1f}" y1="{top_y:.1f}" x2="{cx + 4:.1f}" y2="{top_y:.1f}" stroke="{PALETTE["text"]}" stroke-width="1.2"/>')
                lines.append(f'  <line x1="{cx - 4:.1f}" y1="{bot_y:.1f}" x2="{cx + 4:.1f}" y2="{bot_y:.1f}" stroke="{PALETTE["text"]}" stroke-width="1.2"/>')
            label_y = min(by - 5, y_pos(min(y_max * 0.96, val + (err or 0))) - 4)
            lines.append(f'  <text x="{bx + bw / 2:.1f}" y="{label_y:.1f}" text-anchor="middle" font-size="10" fill="{PALETTE["text"]}">{val:.2f}</text>')
        lines.append(f'  <text x="{gx:.1f}" y="{pad_t + plot_h + 22}" text-anchor="middle" font-size="12" font-weight="600" fill="{PALETTE["text"]}">{g_label}</text>')

    lines.append("</svg>")
    out_path.write_text("\n".join(lines) + "\n")


def render_png_chart(
    out_png,
    title,
    y_label,
    groups,
    series,
    y_max,
    y_ticks,
    threshold=None,
    bar_width="11pt",
    width="14cm",
    rotate_xticks=False,
):
    """Render a 300-DPI PNG directly via pdflatex (standalone + pgfplots) + pdftoppm."""
    def tex_esc(s):
        return s.replace("_", r"\_").replace("&", r"\&")

    x_labels = [g[0] for g in groups]
    coords_str = ", ".join(x_labels)

    color_defs = []
    for idx, (_, hex_c) in enumerate(series):
        rgb = hex_c.lstrip("#")
        color_defs.append(f"\\definecolor{{c{idx}}}{{HTML}}{{{rgb}}}")

    plots = []
    for si, (s_name, _) in enumerate(series):
        pts = []
        for g_label, g_vals in groups:
            val, err = g_vals[si]
            v = 0.0 if val is None else val
            e = 0.0 if err is None else err
            pts.append(f"({g_label}, {v:.3f}) +- (0, {e:.3f})")
        plots.append(
            f"\\addplot+[fill=c{si}, draw=c{si}, error bars/.cd, y dir=both, y explicit, "
            f"error bar style={{color=black, line width=0.6pt}}] coordinates {{\n  "
            + "\n  ".join(pts)
            + "\n};"
        )

    thresh_line = ""
    if threshold is not None:
        t_val, t_label = threshold
        thresh_line = (
            f"\\draw[red, thick, dashed] (axis cs:{x_labels[0]},{t_val}) -- "
            f"(axis cs:{x_labels[-1]},{t_val}) node[anchor=south east, font=\\scriptsize] {{{tex_esc(t_label)}}};"
        )

    legend_items = ", ".join(tex_esc(s[0]) for s in series)
    xtick_rot = r"x tick label style={rotate=25, anchor=east}," if rotate_xticks else ""
    legend_y = "-0.28" if rotate_xticks else "-0.18"
    tex = rf"""\documentclass[border=6pt]{{standalone}}
\usepackage{{pgfplots}}
\usepackage{{xcolor}}
\pgfplotsset{{compat=1.18}}
{chr(10).join(color_defs)}
\begin{{document}}
\begin{{tikzpicture}}
\begin{{axis}}[
    ybar,
    bar width={bar_width},
    width={width},
    height=7.5cm,
    title={{\textbf{{{tex_esc(title)}}}}},
    ylabel={{{tex_esc(y_label)}}},
    symbolic x coords={{{coords_str}}},
    xtick=data,
    enlarge x limits=0.22,
    ymin=0, ymax={y_max},
    ytick={{{", ".join(str(t) for t in y_ticks)}}},
    ymajorgrids=true,
    grid style=dashed,{(" " + xtick_rot) if xtick_rot else ""}
    legend style={{at={{(0.5,{legend_y})}}, anchor=north, legend columns=3, font=\footnotesize, draw=none}},
    nodes near coords,
    nodes near coords style={{font=\tiny, rotate=90, anchor=west, color=black}},
    /pgf/number format/fixed,
    /pgf/number format/precision=2,
]
{chr(10).join(plots)}
{thresh_line}
\legend{{{legend_items}}}
\end{{axis}}
\end{{tikzpicture}}
\end{{document}}
"""
    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        tex_file = tmp_path / "chart.tex"
        tex_file.write_text(tex)
        res = subprocess.run(
            ["pdflatex", "-interaction=nonstopmode", "-output-directory", str(tmp_path), str(tex_file)],
            capture_output=True,
            text=True,
        )
        if res.returncode != 0:
            raise RuntimeError(tex + "\n---\n" + res.stdout)
        prefix = tmp_path / "out"
        subprocess.run(
            ["pdftoppm", "-png", "-r", "300", "-singlefile", str(tmp_path / "chart.pdf"), str(prefix)],
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        out_png.write_bytes((tmp_path / "out.png").read_bytes())


def main():
    os.makedirs(CHARTS, exist_ok=True)

    b1_rows = read_csv(RESULTS / "bench1_io_verified.csv")
    tiers = [("small", "Small (1.20 MB)"), ("medium", "Medium (4.81 MB)"), ("large", "Large (19.23 MB)")]
    b1_series = [
        ("CPU Gen (-O3)", PALETTE["blue"]),
        ("Cold Total Load", PALETTE["red"]),
        ("Warm Total Load", PALETTE["green"]),
        ("F_NOCACHE Read", PALETTE["amber"]),
        ("Alloc Only", PALETTE["slate"]),
    ]
    b1_groups = []
    for key, label in tiers:
        sub = [r for r in b1_rows if r["tier"] == key]
        b1_groups.append((label, [
            mean_std([float(r["gen_ms_mean"]) for r in sub]),
            mean_std([float(r["cold_total_load_ms_mean"]) for r in sub]),
            mean_std([float(r["warm_total_load_ms_mean"]) for r in sub]),
            mean_std([float(r["nocache_read_ms_mean"]) for r in sub]),
            mean_std([float(r["allocation_ms_mean"]) for r in sub]),
        ]))

    b2_cold = read_csv(RESULTS / "bench2_io_cold.csv")
    b2_warm = read_csv(RESULTS / "bench2_io_warm.csv")
    b2_eq = read_csv(RESULTS / "bench2_warm_equal_mem.csv")

    def find_row(rows, movement, method):
        for r in rows:
            if r["movement"] == movement and r["method"] == method:
                return r
        return None

    p95_series = [
        ("On-Demand", PALETTE["red"]),
        ("Prefetch / Directional", PALETTE["blue"]),
        ("Neighbor-4", PALETTE["green"]),
    ]
    p95_groups = []
    for mv, label, m2 in [
        ("sequential", "Sequential", "prefetch"),
        ("random", "Random", "prefetch"),
        ("grid_walk", "2D Grid Walk", "directional"),
    ]:
        r_od = find_row(b2_cold, mv, "on_demand")
        r_p1 = find_row(b2_cold, mv, m2)
        r_n4 = find_row(b2_cold, mv, "neighbor_4")
        p95_groups.append((label, [
            (float(r_od["p95_frame_ms_mean"]), float(r_od["p95_frame_ms_std"])),
            (float(r_p1["p95_frame_ms_mean"]), float(r_p1["p95_frame_ms_std"])),
            (float(r_n4["p95_frame_ms_mean"]), float(r_n4["p95_frame_ms_std"])) if r_n4 else (None, None),
        ]))

    wait_series = [
        ("Cold (120 MB)", PALETTE["red"]),
        ("Warm (120 MB)", PALETTE["blue"]),
        ("Warm Equal-Mem (170 MB)", PALETTE["purple"]),
    ]
    wait_groups = []
    for mv, mth, label in [
        ("sequential", "on_demand", "Seq On-Demand"),
        ("sequential", "prefetch", "Seq Prefetch"),
        ("random", "on_demand", "Rand On-Demand"),
        ("random", "prefetch", "Rand Prefetch"),
        ("grid_walk", "on_demand", "Grid On-Demand"),
        ("grid_walk", "directional", "Grid Direct"),
        ("grid_walk", "neighbor_4", "Grid Neighbor-4"),
    ]:
        rc = find_row(b2_cold, mv, mth)
        rw = find_row(b2_warm, mv, mth)
        re = find_row(b2_eq, mv, mth)
        wait_groups.append((label, [
            (float(rc["wait_ms_mean"]), float(rc["wait_ms_std"])),
            (float(rw["wait_ms_mean"]), float(rw["wait_ms_std"])),
            (float(re["wait_ms_mean"]), float(re["wait_ms_std"])) if re else (None, None),
        ]))

    grid_series = [
        ("Cold Requested (MB)", PALETTE["amber"]),
        ("Warm Requested (MB)", PALETTE["blue"]),
    ]
    grid_groups = []
    for mth, label in [("on_demand", "On-Demand"), ("directional", "Directional"), ("neighbor_4", "Neighbor-4")]:
        rc = find_row(b2_cold, "grid_walk", mth)
        rw = find_row(b2_warm, "grid_walk", mth)
        grid_groups.append((label, [
            (float(rc["bytes_requested_mb_mean"]), 0.0),
            (float(rw["bytes_requested_mb_mean"]), 0.0),
        ]))

    specs = [
        ("b1", "Benchmark 1 (-O3, Apple M2): CPU Generation vs. SSD/Cache Loading", "Time (ms)", b1_groups, b1_series, 24, [0, 5, 10, 15, 20], None, "9pt", "14cm", False),
        ("b2_1", "Benchmark 2 (Cold Purged, 10 ms work): P95 Frame Time vs. 33 ms Budget", "P95 Frame Time (ms)", p95_groups, p95_series, 95, [0, 20, 40, 60, 80], (33.0, "33 ms (30 FPS stall limit)"), "13pt", "13.5cm", False),
        ("b2_3", "Benchmark 2: Total Asset Wait Time (Cold vs. Warm vs. Equal-Memory)", "Total Wait (ms)", wait_groups, wait_series, 1060, [0, 200, 400, 600, 800, 1000], None, "7pt", "16.5cm", True),
        ("b2_2", "Benchmark 2 (2D Grid Walk): Storage Data Requested (MB)", "Requested Data (MB)", grid_groups, grid_series, 1750, [0, 400, 800, 1200, 1600], None, "16pt", "12.5cm", False),
    ]

    for stem, title, ylab, grps, ser, ymax, ticks, thresh, bw, w, rot in specs:
        draw_svg_chart(CHARTS / f"{stem}.svg", title, ylab, grps, ser, ymax, ticks, thresh)
        render_png_chart(CHARTS / f"{stem}.png", title, ylab, grps, ser, ymax, ticks, thresh, bw, w, rot)

    print("Generated SVG & PNG charts in", CHARTS)
    for p in sorted(CHARTS.glob("*.png")):
        print(" -", p.name)


if __name__ == "__main__":
    main()
