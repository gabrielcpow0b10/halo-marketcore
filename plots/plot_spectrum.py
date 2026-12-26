#!/usr/bin/env python3
"""Draw order lifetimes like an emission spectrum: each spike is a bright line.

usage: plot_spectrum.py <spikes.txt> <histogram.csv> <output.png>

Position is the lifetime on a log scale. Lines are the 20 largest spikes, and
brightness grows with how many times more common each one is than its
surroundings. The faint glow behind them is the histogram of all lifetimes.
Color only follows position: violet is fast, red is slow.
"""
import csv
import re
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

W, H = 1400, 1400
LEFT, RIGHT = np.log10(7), np.log10(32000)  # ms
LABELS = [{10: "10 ms", 30: "30 ms", 100: "100 ms", 300: "300 ms", 1000: "1 s", 5000: "5 s", 20000: "20 s"},
          {50: "50 ms", 500: "500 ms", 2000: "2 s", 10000: "10 s"}]

with open(sys.argv[1]) as f:
    spikes = [(np.log10(float(a)), float(c)) for a, c in
              re.findall(r"^\s+([\d.]+) to [\d.]+\s+[\d.]+\s+([\d.]+)", f.read(), re.M)]
with open(sys.argv[2], newline="") as f:
    rows = [r for r in csv.DictReader(f) if int(r["from_ns"]) > 0]

x = np.linspace(LEFT, RIGHT, W)
centers = [np.log10((int(r["from_ns"]) * int(r["to_ns"])) ** 0.5 / 1e6) for r in rows]
glow = np.interp(x, centers, [int(r["withdrawn"]) for r in rows])
smooth = np.exp(-0.5 * (np.arange(-120, 121) / 40) ** 2)
glow = np.convolve(np.pad(glow, 120, mode="edge"), smooth / smooth.sum(), mode="valid")
light = 0.16 * glow / glow.max()          # colored light
core = np.zeros(W)                        # white center of each line
strongest = np.log10(max(ratio for _, ratio in spikes))
for at, ratio in spikes:
    power = np.log10(ratio) / strongest
    d = (x - at) / (RIGHT - LEFT) * W     # distance in pixels
    light += (0.35 + 0.65 * power) * np.exp(-0.5 * (d / 2.6) ** 2)
    light += 0.55 * power ** 1.5 * np.exp(-np.abs(d) / (5 + 22 * power))
    core += power ** 1.2 * np.exp(-0.5 * (d / 1.7) ** 2)

# Violet to red, like visible light.
stops = [(0.58, 0.32, 1.00), (0.25, 0.45, 1.00), (0.10, 0.85, 0.95), (0.25, 0.95, 0.45),
         (1.00, 0.88, 0.25), (1.00, 0.52, 0.15), (1.00, 0.22, 0.22)]
place = np.linspace(0, 1, len(stops))
hue = np.stack([np.interp(np.linspace(0, 1, W), place, [s[k] for s in stops]) for k in range(3)], axis=1)
line = np.clip(hue * light[:, None] + 0.9 * core[:, None], 0, 1)

y = np.linspace(-1, 1, H)
fade = np.clip((1 - np.abs(y)) / 0.10, 0, 1) ** 0.8   # soft top and bottom edges
image = line[None, :, :] * fade[:, None, None]
background = np.array([0.027, 0.031, 0.047])
image = background + image * (1 - background)

fig = plt.figure(figsize=(10, 12), facecolor=tuple(background))
ax = fig.add_axes([0.03, 0.125, 0.94, 0.845])
ax.imshow(image, extent=[LEFT, RIGHT, 0, 1], aspect="auto", interpolation="bilinear")
ax.axis("off")
for row, names in enumerate(LABELS):
    for ms, name in names.items():
        ax.text(np.log10(ms), -0.025 - 0.045 * row, name, ha="center", va="top", fontsize=17,
                color="#f2f2f2" if row == 0 else "#a9adb8")
fig.savefig(sys.argv[3], dpi=140, facecolor=fig.get_facecolor())
print(f"{len(spikes)} lines, saved {sys.argv[3]}")
