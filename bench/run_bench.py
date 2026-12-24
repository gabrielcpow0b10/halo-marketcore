#!/usr/bin/env python3
"""Benchmark the ITCH readers: randomized rounds, mean with 95% CI.

Each round runs every configuration once, in random order, so slow drifts
(temperature, background load) do not favour any reader. Round 0 is a
warm-up and is discarded. Times are wall-clock and include process start.
"""
import argparse
import csv
import math
import random
import re
import statistics
import subprocess
import sys
import time

# Two-sided 95% Student t critical values, indexed by degrees of freedom.
T95 = [0, 12.706, 4.303, 3.182, 2.776, 2.571, 2.447, 2.365, 2.306, 2.262,
       2.228, 2.201, 2.179, 2.160, 2.145, 2.131, 2.120, 2.110, 2.101, 2.093]

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("file", help="uncompressed ITCH file (FILE.gz must sit next to it)")
    ap.add_argument("--rounds", type=int, default=10)
    ap.add_argument("--seed", type=int, default=2019)
    ap.add_argument("--out", default="bench/results.csv")
    args = ap.parse_args()
    if not 2 <= args.rounds <= 20:
        ap.error("--rounds must be between 2 and 20")

    f = args.file
    configs = {
        "gzip + fread": f"gunzip -c '{f}.gz' | ./build/itch_count",
        "fread": f"./build/itch_count < '{f}'",
        "mmap": f"./build/itch_count_mmap '{f}'",
        "chunked read": f"./build/itch_count_chunked '{f}'",
        "cat (no parsing)": f"cat '{f}' > /dev/null",
    }
    rng = random.Random(args.seed)
    times = {name: [] for name in configs}
    rows = []
    total = None

    for rnd in range(args.rounds + 1):
        order = list(configs)
        rng.shuffle(order)
        for pos, name in enumerate(order):
            start = time.perf_counter()
            p = subprocess.run(configs[name], shell=True, capture_output=True, text=True)
            secs = time.perf_counter() - start
            if p.returncode != 0 or p.stderr:
                sys.exit(f"{name} failed: {p.stderr}")
            m = re.search(r"total\s+(\d+) messages", p.stdout)
            if m:
                count = int(m.group(1))
                total = total or count
                if count != total:
                    sys.exit(f"{name}: got {count} messages, expected {total}")
            label = "warm-up" if rnd == 0 else f"round {rnd}/{args.rounds}"
            print(f"{label:12} {name:18} {secs:7.2f} s", flush=True)
            if rnd > 0:
                times[name].append(secs)
                rows.append([rnd, pos, name, f"{secs:.4f}"])

    with open(args.out, "w", newline="") as fh:
        w = csv.writer(fh)
        w.writerow(["round", "position", "reader", "seconds"])
        w.writerows(rows)

    n = args.rounds
    print(f"\n{total:,} messages, {n} rounds, seed {args.seed}\n")
    print("| Reader | Time (s), mean ± 95% CI | Min to max (s) | M msg/s |")
    print("|---|---|---|---|")
    for name, xs in times.items():
        mean = statistics.mean(xs)
        half = T95[n - 1] * statistics.stdev(xs) / math.sqrt(n)
        rate = "n/a" if name.startswith("cat") else f"{total / mean / 1e6:.1f}"
        print(f"| {name} | {mean:.2f} ± {half:.2f} | {min(xs):.2f} to {max(xs):.2f} | {rate} |")

if __name__ == "__main__":
    main()
