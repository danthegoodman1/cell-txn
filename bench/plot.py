#!/usr/bin/env python3
"""Draw the README charts from compare-revisions.sh output, using only Python 3."""

import csv
import math
import subprocess
import sys
from collections import defaultdict
from pathlib import Path
from statistics import median


def load(path):
    # Use the same count, rate and error checks as the printed summary.
    subprocess.run([Path(__file__).with_name("median.sh"), path],
                   check=True, stdout=subprocess.DEVNULL)
    samples = defaultdict(list)
    with open(path, newline="") as f:
        for r in csv.DictReader(f):
            if "elapsed_s" not in r:
                sys.exit("The charts require successful commits per elapsed second")
            key = (r["system"], int(r["clients"]), r["workload"], r["hot"],
                   r["warehouses"], r["theta"], r["disjoint"], r["think_ms"])
            samples[key].append(float(r["commits_per_s"]))
    if len(samples) != 112 or any(len(v) != 3 for v in samples.values()):
        sys.exit("Expected three samples for each of the 112 configurations")
    return {k: median(v) for k, v in samples.items()}


def rates(data, workload="ledger", hot="", wh="1", theta="0.90", think="0.0", clients=128):
    args = clients, workload, hot, wh, theta, "0.50", think
    return data[("innodb-serializable",) + args], data[("celltnx-cell+delta-stack",) + args]


def draw(data, out, theme, bg, ink, muted, rule, blue):
    svg = []

    def start(title, height):
        svg.clear()
        svg.append(f'<svg xmlns="http://www.w3.org/2000/svg" width="960" height="{height}" '
                   f'viewBox="0 0 960 {height}" font-family="Arial, sans-serif">')
        svg.append(f'<title>{title}</title>')
        svg.append(f'<rect x="1" y="1" width="958" height="{height-2}" rx="14" fill="{bg}" stroke="{rule}"/>')
        text(28, 45, title, 27, bold=True)

    def save(name):
        (out / f"{name}-{theme}.svg").write_text("\n".join(svg + ["</svg>", ""]), encoding="utf-8")

    def text(x, y, label, size=17, color=ink, align="start", bold=False):
        svg.append(f'<text x="{x:.1f}" y="{y}" fill="{color}" font-size="{size}" '
                   f'font-weight="{700 if bold else 400}" text-anchor="{align}">{label}</text>')

    def line(x1, y1, x2, y2, color=rule, width=1):
        svg.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" '
                   f'stroke="{color}" stroke-width="{width}"/>')

    def marker(x, y, color):
        if color == blue:
            svg.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="6" fill="{color}" stroke="{bg}"/>')
        else:
            svg.append(f'<rect x="{x-5:.1f}" y="{y-5:.1f}" width="10" height="10" fill="{color}" stroke="{bg}"/>')

    rows = [
        ("One hot account", rates(data, hot="1")),
        ("One hot account, 1 ms pauses", rates(data, hot="1", think="1.0")),
        ("Ten hot accounts", rates(data, hot="10")),
        ("Uniform transfers", rates(data, hot="0")),
        ("TPC-C, 1 warehouse", rates(data, "tpcc")),
        ("TPC-C, 4 warehouses", rates(data, "tpcc", wh="4")),
        ("Users, heavy skew", rates(data, "users", theta="0.99")),
        ("Users, mild skew", rates(data, "users", theta="0.50")),
    ]
    start("Successful commits per second", 544)
    text(932, 43, "128 clients  ·  SERIALIZABLE", 18, muted, "end")
    text(28, 75, "MySQL 8.4.13   ·   EC2 i7i.12xlarge   ·   Instance-store NVMe   ·   Sync on commit", 16, muted)
    text(28, 121, "Workload", 16, muted, bold=True)
    text(376, 121, "InnoDB", 16, muted, "end", True)
    text(490, 121, "celltnx", 16, blue, "end", True)
    text(932, 121, "celltnx ÷ InnoDB   ·   log scale", 16, muted, "end")
    line(28, 136, 932, 136)

    def position(ratio):
        return 550 + 45 * math.log2(ratio)

    for tick in (1, 2, 5, 10, 20, 50, 100):
        x = position(tick)
        line(x, 136, x, 490, muted if tick == 1 else rule)
        text(x, 516, f"{tick}×", 15, muted, "middle")
    for i, (name, (base, current)) in enumerate(rows):
        y = 159 + i * 44
        ratio = current / base
        text(28, y+6, name)
        text(376, y+6, f"{base:,.0f}", 18, muted, "end")
        text(490, y+6, f"{current:,.0f}", 18, blue, "end", True)
        line(position(1), y, position(ratio), y, blue, 4)
        marker(position(ratio), y, blue)
        text(932, y+6, f"{ratio:.{2 if ratio < 2 else 1}f}×", 18, ink, "end", True)
    save("speedup")

    start("Ledger commits per second", 400)
    marker(535, 39, muted)
    text(550, 45, "InnoDB SERIALIZABLE", 17, muted)
    marker(765, 39, blue)
    text(780, 45, "celltnx cell+delta", 17, blue, bold=True)
    clients = (8, 32, 128, 256)
    panels = [[rates(data, hot=h, clients=n) for n in clients] for h in ("1", "0")]
    top = max(max(pair) for panel in panels for pair in panel)
    step = math.ceil(top / 40000) * 10000
    for left, title, panel in zip((30, 500), ("One hot account", "Uniform transfers"), panels):
        text(left, 97, title, 20, bold=True)
        xs = [left + 60 + 53 * math.log2(n / clients[0]) for n in clients]
        for tick in range(5):
            y = 321 - 49 * tick
            line(xs[0]-6, y, xs[-1]+6, y)
            text(left+42, y+5, f"{tick*step//1000}k" if tick else "0", 15, muted, "end")
        for x, n in zip(xs, clients):
            text(x, 347, n, 16, muted, "middle")
        text(left+193, 380, "Clients (log scale)", 15, muted, "middle")
        for values, color in zip(zip(*panel), (muted, blue)):
            points = [(x, 321 - 49 * v / step) for x, v in zip(xs, values)]
            for p, q in zip(points, points[1:]):
                line(*p, *q, color, 3)
            for p in points:
                marker(*p, color)
            text(xs[-1]+15, round(points[-1][1])+6, f"{values[-1]:,.0f}", 17, color, bold=True)
    save("scaling")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("Usage: python3 bench/plot.py results.csv docs/images")
    data, out = load(sys.argv[1]), Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    draw(data, out, "light", "#ffffff", "#17212d", "#596978", "#d5dce4", "#0969da")
    draw(data, out, "dark", "#0d1117", "#f0f6fc", "#a4b2c0", "#303b47", "#58a6ff")
