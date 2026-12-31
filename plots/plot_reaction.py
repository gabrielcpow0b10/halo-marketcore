#!/usr/bin/env python3
"""Draw how much a warning is worth against how fast an order reacts to it.

usage: plot_reaction.py <output.png> <label=withdraw.txt> [<label=withdraw.txt> ...]

The warning: 25% of the shares in front were executed within 0.1 s. Bands are
the 95% intervals printed by itch_withdraw.
"""
import re
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

RULES = {1: "25% in 0.1 s, 1 us", 10: "25% in 0.1 s, 10 us", 30: "25% in 0.1 s, 30 us",
         100: "25% in 0.1 s, 100 us", 300: "25% in 0.1 s, 300 us", 1000: "25% eaten in 0.1 s"}
STYLES = [("#0072B2", "o"), ("#D55E00", "s"), ("#009E73", "^"), ("#7A5195", "D")]
INK, MUTED = "#1b2430", "#5a6675"


def read_saved(path):
    """Return cents saved per filled share and half its interval, in the order of RULES."""
    with open(path) as f:
        text = f.read()
    rows = [re.search("^" + re.escape(name) + r" .* ([+-][\d.]+) \+/- ([\d.]+)$", text, re.M)
            for name in RULES.values()]
    return [float(r[1]) for r in rows], [float(r[2]) for r in rows]


days = [arg.split("=", 1) for arg in sys.argv[2:]]
if len(days) > len(STYLES):
    sys.exit(f"at most {len(STYLES)} days")
fig, ax = plt.subplots(figsize=(10, 6), facecolor="white")
x = list(RULES)
for (label, path), (color, marker) in zip(days, STYLES):
    saved, half = read_saved(path)
    ax.fill_between(x, [s - h for s, h in zip(saved, half)], [s + h for s, h in zip(saved, half)],
                    color=color, alpha=0.15, linewidth=0)
    ax.plot(x, saved, color=color, marker=marker, markersize=8, linewidth=2, label=label)
    print(label, *(f"{t} us: {s:+.3f} +/- {h:.3f}" for t, s, h in zip(x, saved, half)), sep="\n  ")
ax.axhline(0, color=MUTED, linewidth=1)
ax.set_xscale("log")
ax.set_xticks(x, ["1 µs", "10 µs", "30 µs", "100 µs", "300 µs", "1 ms"])
ax.minorticks_off()
ax.set_xlabel("Time to get out of the line after the warning", fontsize=13, color=INK)
ax.set_ylabel("Cents saved per filled share, against staying", fontsize=13, color=INK)
ax.tick_params(labelsize=12, colors=MUTED, length=0)
ax.grid(axis="y", color="#e4e9ef")
ax.set_axisbelow(True)
for side in ax.spines.values():
    side.set_visible(False)
ax.legend(frameon=False, fontsize=13, labelcolor=INK)
fig.tight_layout()
fig.savefig(sys.argv[1], dpi=140)
