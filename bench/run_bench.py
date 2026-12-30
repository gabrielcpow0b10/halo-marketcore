#!/usr/bin/env python3
"""Benchmark the ITCH readers: randomized rounds, mean with 95% CI.

Each round runs every configuration once, in random order, so slow drifts
(temperature, background load) do not favour any reader. Round 0 is a
warm-up and is discarded. Times are wall-clock and include process start.
With --cold the file cache is emptied before each run, so the input comes from
the disk. Without it, a file that fits in memory may be read from memory.

Writes the raw timings to a CSV file and a description of the run (commit,
compiler, machine, SHA-256 of the input) to a JSON file next to it.
"""
import argparse
import csv
import datetime
import hashlib
import json
import math
import os
import pathlib
import platform
import random
import re
import statistics
import subprocess
import sys
import time

# Two-sided 95% Student t critical values, indexed by degrees of freedom.
T95 = [0, 12.706, 4.303, 3.182, 2.776, 2.571, 2.447, 2.365, 2.306, 2.262,
       2.228, 2.201, 2.179, 2.160, 2.145, 2.131, 2.120, 2.110, 2.101, 2.093]
BUILD = pathlib.Path("build")


def mean_ci(xs):
    return statistics.mean(xs), T95[len(xs) - 1] * statistics.stdev(xs) / math.sqrt(len(xs))


def show(half):
    return "<0.01" if half < 0.005 else f"{half:.2f}"


def run(name, path):
    """Run one configuration. Return its message count, or None for cat."""
    if name == "gzip + fread":
        with subprocess.Popen(["gunzip", "-c", path + ".gz"], stdout=subprocess.PIPE) as gz:
            p = subprocess.run([BUILD / "itch_count"], stdin=gz.stdout, capture_output=True, text=True)
            gz.stdout.close()
            if gz.wait() != 0:
                sys.exit(f"{name}: gunzip exited with {gz.returncode}")
    elif name == "fread":
        with open(path, "rb") as f:
            p = subprocess.run([BUILD / "itch_count"], stdin=f, capture_output=True, text=True)
    elif name == "mmap":
        p = subprocess.run([BUILD / "itch_count_mmap", path], capture_output=True, text=True)
    elif name == "chunked read":
        p = subprocess.run([BUILD / "itch_count_chunked", path], capture_output=True, text=True)
    else:
        p = subprocess.run(["cat", path], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    if p.returncode != 0 or p.stderr:
        sys.exit(f"{name} failed with exit code {p.returncode}: {p.stderr}")
    if name.startswith("cat"):
        return None
    m = re.search(r"^total\s+(\d+) messages", p.stdout, re.M)
    if m is None:
        sys.exit(f"{name}: no message count in its output")
    return int(m.group(1))


def output(*command):
    """First line printed by a command, or None if it is not available."""
    try:
        p = subprocess.run(command, capture_output=True, text=True)
    except OSError:
        return None
    lines = p.stdout.strip().splitlines()
    return lines[0] if p.returncode == 0 and lines else None


def forget_cached_files():
    """Empty the file cache of Linux or macOS. Needs sudo; run `sudo -v` first."""
    if platform.system() == "Darwin":
        command = ["purge"]
    else:
        command = ["tee", "/proc/sys/vm/drop_caches"]
    os.sync()
    p = subprocess.run(["sudo", "-n", *command], input="1", capture_output=True, text=True)
    if p.returncode != 0:
        sys.exit(f"--cold could not empty the file cache, run `sudo -v` first: {p.stderr.strip()}")


def git_state():
    """Commit and local changes, read before any result file is written."""
    return {
        "commit": output("git", "rev-parse", "HEAD"),
        "uncommitted_changes": output("git", "status", "--porcelain", "--untracked-files=no") is not None,
    }


def describe(path, args, git):
    cache = {}
    for line in (BUILD / "CMakeCache.txt").read_text().splitlines():
        m = re.match(r"(\w+):\w+=(.*)", line)
        if m:
            cache[m.group(1)] = m.group(2)
    build_type = cache.get("CMAKE_BUILD_TYPE") or "Release"  # default in CMakeLists.txt
    cpu = output("sysctl", "-n", "machdep.cpu.brand_string")
    if cpu is None and os.path.exists("/proc/cpuinfo"):
        m = re.search(r"model name\s*:\s*(.*)", pathlib.Path("/proc/cpuinfo").read_text())
        cpu = m.group(1) if m else None
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(8 << 20), b""):
            digest.update(block)
    return {
        "date_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds"),
        **git,
        "compiler": output(cache.get("CMAKE_CXX_COMPILER", "c++"), "--version"),
        "build_type": build_type,
        "flags": f"{cache.get('CMAKE_CXX_FLAGS', '')} "
                 f"{cache.get('CMAKE_CXX_FLAGS_' + build_type.upper(), '')}".strip(),
        "system": f"{platform.system()} {platform.release()} {platform.machine()}",
        "cpu": cpu,
        "memory_bytes": os.sysconf("SC_PAGE_SIZE") * os.sysconf("SC_PHYS_PAGES"),
        "input": os.path.basename(path),
        "input_bytes": os.path.getsize(path),
        "input_sha256": digest.hexdigest(),
        "rounds": args.rounds,
        "seed": args.seed,
        "cold": args.cold,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("file", help="uncompressed ITCH file (FILE.gz must sit next to it)")
    ap.add_argument("--rounds", type=int, default=10)
    ap.add_argument("--seed", type=int, default=2019)
    ap.add_argument("--cold", action="store_true",
                    help="empty the file cache before every run (needs sudo)")
    ap.add_argument("--out", default="bench/results.csv")
    args = ap.parse_args()
    if not 2 <= args.rounds <= 20:
        ap.error("--rounds must be between 2 and 20")

    names = ["gzip + fread", "fread", "mmap", "chunked read", "cat (no parsing)"]
    git = git_state()
    rng = random.Random(args.seed)
    times = {name: [] for name in names}
    rows = []
    total = None

    for rnd in range(args.rounds + 1):
        order = list(names)
        rng.shuffle(order)
        for pos, name in enumerate(order):
            if args.cold:
                forget_cached_files()
            start = time.perf_counter()
            count = run(name, args.file)
            secs = time.perf_counter() - start
            if count is not None:
                total = count if total is None else total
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
    print("\nhashing the input...", flush=True)
    meta = pathlib.Path(args.out).with_suffix(".json")
    meta.write_text(json.dumps(describe(args.file, args, git), indent=2) + "\n")

    print(f"\n{total:,} messages, {args.rounds} rounds, seed {args.seed}\n")
    print("| Reader | Time (s), mean ± 95% CI | Min to max (s) | M msg/s |")
    print("|---|---|---|---|")
    for name, xs in times.items():
        mean, half = mean_ci(xs)
        rate = "n/a" if name.startswith("cat") else f"{total / mean / 1e6:.1f}"
        print(f"| {name} | {mean:.2f} ± {show(half)} | {min(xs):.2f} to {max(xs):.2f} | {rate} |")
    mean, half = mean_ci([a - b for a, b in zip(times["gzip + fread"], times["fread"])])
    print(f"\ngzip minus fread, paired by round: {mean:.2f} ± {show(half)} s")
    print(f"wrote {args.out} and {meta}")


if __name__ == "__main__":
    main()
