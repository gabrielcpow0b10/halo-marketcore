#!/usr/bin/env python3
"""Plot how long orders live before they are withdrawn.

usage: plot_lifetimes.py <histogram.csv> <output.png>
"""
import csv
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

INK, GRAY, GRID, BLUE = "#191919", "#666666", "#e6e6e6", "#257de0"
TICKS = {1e3: "1 µs", 1e4: "10 µs", 1e5: "100 µs", 1e6: "1 ms", 1e7: "10 ms",
         1e8: "100 ms", 1e9: "1 s", 1e10: "10 s", 6e10: "1 min", 3.6e12: "1 h"}

with open(sys.argv[1], newline="") as f:
    rows = [{k: int(v) for k, v in r.items()} for r in csv.DictReader(f)]
orders = sum(r["withdrawn"] + r["executed"] for r in rows)

# Share of all orders in each bin, and running total at each bin's right edge.
share = [100 * r["withdrawn"] / orders for r in rows]
right = [r["to_ns"] for r in rows]
total, running = [], 0
for r in rows:
    running += r["withdrawn"]
    total.append(100 * running / orders)

plt.rcParams.update({"font.family": "sans-serif", "font.size": 12,
                     "text.color": INK, "axes.edgecolor": GRID,
                     "xtick.color": GRAY, "ytick.color": GRAY})
fig, (top, low) = plt.subplots(2, 1, figsize=(10, 8), sharex=True)
fig.subplots_adjust(left=0.08, right=0.96, top=0.85, bottom=0.10, hspace=0.28)

# The first bin starts at 0, which has no place on a log axis; its total is
# still part of the running total below.
top.bar([r["from_ns"] for r in rows[1:]], share[1:],
        width=[r["to_ns"] - r["from_ns"] for r in rows[1:]],
        align="edge", color=BLUE, edgecolor="white", linewidth=0.8)
low.plot(right, total, color=BLUE, linewidth=2, solid_capstyle="round")

for limit, name in ((1e6, "1 ms"), (1e8, "100 ms"), (1e9, "1 s")):
    y = total[right.index(int(limit))]
    low.plot(limit, y, "o", markersize=9, color=BLUE, markeredgecolor="white",
             markeredgewidth=2)
    low.annotate(f"{y:.1f}% within {name}", (limit, y), xytext=(-10, 8),
                 textcoords="offset points", ha="right")
    print(f"withdrawn within {name}: {y:.2f}%")

top.set_title("When orders are withdrawn (% of all orders in each time bin)",
              loc="left", fontsize=12, color=GRAY)
low.set_title("Running total (% of all orders withdrawn so far)",
              loc="left", fontsize=12, color=GRAY)
top.set_ylim(bottom=0)
low.set_ylim(0, 100)
low.set_xscale("log")
low.set_xlim(1e3, 3e13)
low.set_xticks(list(TICKS), list(TICKS.values()))
low.minorticks_off()
low.set_xlabel("Time since the order was placed (log scale)", color=GRAY)
for ax in (top, low):
    ax.grid(axis="y", color=GRID, linewidth=1)
    ax.set_axisbelow(True)
    ax.tick_params(length=0, labelbottom=True)
    ax.tick_params(axis="x", pad=9)
    ax.spines[["top", "right", "left"]].set_visible(False)
    ax.yaxis.set_major_formatter(lambda v, _: f"{v:g}%")

fig.text(0.08, 0.945, "How long do NASDAQ orders live before they are withdrawn?",
         fontsize=17, fontweight="bold")
fig.text(0.08, 0.908, f"{orders / 1e6:.1f} million orders, January 30, 2019. "
         "A replaced order counts as the same order.", color=GRAY)
fig.savefig(sys.argv[2], dpi=160)
print(f"{orders:,} orders, saved {sys.argv[2]}")
