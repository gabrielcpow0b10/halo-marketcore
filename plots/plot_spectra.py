#!/usr/bin/env python3
"""Draw the lifetime spikes of several days, one spectrum above the other.

usage: plot_spectra.py <output.png> <label=spikes.txt> [<label=spikes.txt> ...]

Position is the lifetime on a log scale, the same for every day. Lines are the
20 largest spikes of each day, and brightness grows with the share of the day's
orders in the spike, on one log scale for all days. Color only follows position.
"""
import re
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

W, H = 1400, 420
LEFT, RIGHT = np.log10(6), np.log10(38000)  # ms
FAINTEST, BRIGHTEST = np.log10(0.015), np.log10(1.75)  # percent of the day's orders
LABELS = {10: "10 ms", 30: "30 ms", 100: "100 ms", 500: "500 ms", 1000: "1 s", 5000: "5 s", 20000: "20 s"}
BACKGROUND = np.array([0.027, 0.031, 0.047])

# Violet to red, like visible light.
STOPS = [(0.58, 0.32, 1.00), (0.25, 0.45, 1.00), (0.10, 0.85, 0.95), (0.25, 0.95, 0.45),
         (1.00, 0.88, 0.25), (1.00, 0.52, 0.15), (1.00, 0.22, 0.22)]
HUE = np.stack([np.interp(np.linspace(0, 1, W), np.linspace(0, 1, len(STOPS)), [s[k] for s in STOPS])
                for k in range(3)], axis=1)


def read_spikes(path):
    """Return (log10 of the lifetime in ms, percent of the day's orders) per spike."""
    with open(path) as f:
        rows = re.findall(r"^\s+([\d.]+) to [\d.]+\s+[\d.]+\s+[\d.]+\s+([\d.]+)%", f.read(), re.M)
    return [(np.log10(float(at)), float(share)) for at, share in rows]


def draw(spikes):
    x = np.linspace(LEFT, RIGHT, W)
    light = np.full(W, 0.05)
    core = np.zeros(W)
    for at, share in spikes:
        power = np.clip((np.log10(share) - FAINTEST) / (BRIGHTEST - FAINTEST), 0, 1)
        d = (x - at) / (RIGHT - LEFT) * W  # distance in pixels
        light += (0.18 + 0.82 * power) * np.exp(-0.5 * (d / 2.6) ** 2)
        light += 0.6 * power ** 2 * np.exp(-np.abs(d) / (4 + 24 * power))
        core += power ** 2 * np.exp(-0.5 * (d / 1.9) ** 2)
    line = np.clip(HUE * light[:, None] + 0.95 * core[:, None], 0, 1)
    fade = np.clip((1 - np.abs(np.linspace(-1, 1, H))) / 0.10, 0, 1) ** 0.8
    return BACKGROUND + line[None] * fade[:, None, None] * (1 - BACKGROUND)


days = [arg.split("=", 1) for arg in sys.argv[2:]]
fig, axes = plt.subplots(len(days), 1, figsize=(10, 12), facecolor=tuple(BACKGROUND), squeeze=False)
fig.subplots_adjust(left=0.03, right=0.97, top=0.955, bottom=0.075, hspace=0.16)
for ax, (label, path) in zip(axes[:, 0], days):
    spikes = read_spikes(path)
    ax.imshow(draw(spikes), extent=[LEFT, RIGHT, 0, 1], aspect="auto", interpolation="bilinear")
    ax.axis("off")
    ax.text(LEFT + 0.02, 1.015, label, ha="left", va="bottom", fontsize=19, color="#f2f2f2")
    print(f"{label}: {len(spikes)} lines")
for ms, name in LABELS.items():
    axes[-1, 0].text(np.log10(ms), -0.04, name, ha="center", va="top", fontsize=16, color="#c4c8d2")
fig.savefig(sys.argv[1], dpi=140, facecolor=fig.get_facecolor())
