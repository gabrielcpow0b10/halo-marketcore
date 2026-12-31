#!/usr/bin/env python3
"""Run the built programs on generated files and compare them.

usage: test_programs.py <directory with the programs>
"""
import collections
import pathlib
import re
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools"))
import make_sample  # noqa: E402

READERS = ("itch_count", "itch_count_mmap", "itch_count_chunked")
CHECKERS = ("itch_decode_check", "itch_lifetimes", "itch_spikes", "itch_book", "itch_fills", "itch_withdraw",
            "itch_reactions")
CHUNK = 8 << 20  # bytes per read() in itch_count_chunked


def frame(message):
    return struct.pack(">H", len(message)) + message


def add(time, ref, side, shares, price):
    return make_sample.header(b"A", time) + struct.pack(">QcI8sI", ref, side, shares, b"SAMPLE  ", price)


def execute(time, ref, shares):
    return make_sample.header(b"E", time) + struct.pack(">QIQ", ref, shares, 1)


def delete(time, ref):
    return make_sample.header(b"D", time) + struct.pack(">Q", ref)


def run(directory, program, path):
    if program == "itch_count":
        with open(path, "rb") as f:
            return subprocess.run([directory / program], stdin=f, capture_output=True, text=True)
    return subprocess.run([directory / program, path], capture_output=True, text=True)


def counts(stdout):
    found = re.findall(r"^(\S)\s+(\d+)$", stdout, re.M)
    total = re.search(r"^total\s+(\d+) messages", stdout, re.M)
    return {kind: int(n) for kind, n in found}, int(total.group(1))


def planted_spike():
    """Lifetimes spread evenly from 5 to 60 ms, plus extra orders at 30.05 ms."""
    out = []
    for i in range(40_000):
        born = make_sample.OPEN + i * 10**6
        extra = i % 20 == 0
        died = born + (30_050_000 if extra else 5_000_000 + (i * 7_919_333) % 55_000_000)
        out.append((born, add(born, i + 1, b"B", 100, 10_000)))
        out.append((died, delete(died, i + 1)))
    out.sort(key=lambda m: m[0])
    return b"".join(frame(message) for _, message in out)


def planted_reactions():
    """1000 trades, 4 s apart, each in two messages. One order in four leaves 50 us
    after a trade, and the others far from any. The best price never moves."""
    start, second = make_sample.OPEN + 600 * 10**9, 10**9
    out = [add(start - second, 1, b"B", 1_000_000, 10_000)]  # served by every trade
    for i in range(1000):
        t, a, b, young = start + 4 * i * second, 3 * i + 2, 3 * i + 3, 3 * i + 4
        trade = t + second
        out += [add(t, a, b"B", 100, 10_000), add(t, b, b"B", 100, 10_000)]
        # Too young to count, so it must not look like a reaction.
        out.append(add(trade - 50 * 10**6, young, b"B", 100, 10_000))
        out += [execute(trade, 1, 10), execute(trade, 1, 10)]
        out.append(delete(trade + 50_000, young))
        if i % 2 == 0:
            out.append(delete(trade + 50_000, a))
        out.append(delete(t + 2 * second, b))
        if i % 2 == 1:
            out.append(delete(t + 2 * second, a))
    out.append(delete(make_sample.CLOSE, 1))
    return b"".join(map(frame, out))


def planted_moves():
    """The two best orders leave 50 us apart, 1000 times. Each of them moves the
    price itself, so nobody reacted. A third order leaves far from both."""
    start, second = make_sample.OPEN + 600 * 10**9, 10**9
    out = [add(start - second, 1, b"B", 100, 10_000)]  # stays all day
    for i in range(1000):
        t, a = start + 4 * i * second, 3 * i + 2
        out += [add(t, a + n, b"B", 100, 10_000 + 100 * n) for n in range(3)]
        out += [delete(t + second, a + 2), delete(t + second + 50_000, a + 1), delete(t + 2 * second, a)]
    out.append(delete(make_sample.CLOSE, 1))
    return b"".join(map(frame, out))


def small_book():
    """Five messages before the open. Then: buy 100 at $10.00, sell 120 at $10.05."""
    t = make_sample.OPEN - 10**9
    def add(ref, side, shares, price):
        return make_sample.header(b"A", t) + struct.pack(">QcI8sI", ref, side, shares, b"SAMPLE  ", price)
    return b"".join(map(frame, [
        add(1, b"B", 100, 100_000), add(2, b"S", 200, 100_500), add(3, b"B", 50, 100_200),
        make_sample.header(b"E", t) + struct.pack(">QIQ", 2, 80, 1),
        make_sample.header(b"D", t) + struct.pack(">Q", 3)]))


def main():
    directory = pathlib.Path(sys.argv[1])
    small = list(make_sample.messages(200, 1))
    large = list(make_sample.messages(300_000, 2))
    good = b"".join(map(frame, small))
    big = b"".join(map(frame, large))
    assert len(big) > 2 * CHUNK, "the large file must span several chunks"

    failures = []

    def check(ok, text):
        if not ok:
            failures.append(text)

    with tempfile.TemporaryDirectory() as tmp:
        path = pathlib.Path(tmp) / "input.itch"

        valid = {
            "small": (good, small),
            "several chunks": (big, large),
            "empty file": (b"", []),
            "zero-length message": (b"\0\0" + good, small),
        }
        for name, (data, messages) in valid.items():
            path.write_bytes(data)
            expected = dict(collections.Counter(chr(m[0]) for m in messages))
            for program in READERS:
                p = run(directory, program, path)
                check(p.returncode == 0, f"{name}: {program} exited with {p.returncode}: {p.stderr}")
                if p.returncode == 0:
                    check(counts(p.stdout) == (expected, len(messages)),
                          f"{name}: {program} counted {p.stdout}")
            for program in CHECKERS:
                p = run(directory, program, path)
                check(p.returncode == 0, f"{name}: {program} exited with {p.returncode}: {p.stderr}")

        path.write_bytes(planted_spike())
        p = run(directory, "itch_spikes", path)
        peaks = re.findall(r"^\s+([\d.]+) to", p.stdout, re.M)
        check(peaks == ["30.0"], f"planted spike: itch_spikes found {peaks}")

        path.write_bytes(planted_reactions())
        p = run(directory, "itch_reactions", path)
        band = re.compile(r"10 us to 100 us +([\d.]+)% +([\d.]+)% +([+-][\d.]+)")
        planted, nothing = ("25.00", "0.00", "+25.00"), ("0.00", "0.00", "+0.00")
        per_100 = re.findall(r"(?:of them|counted once) +([+-][\d.]+) ", p.stdout)
        check(band.findall(p.stdout) == [planted, nothing] and per_100 == ["+25.00", "+50.00", "+0.00", "+0.00"],
              f"planted reactions: itch_reactions printed {p.stdout}{p.stderr}")

        path.write_bytes(planted_moves())
        p = run(directory, "itch_reactions", path)
        check(band.findall(p.stdout)[-1:] == [nothing] and "Withdrawals: 1000\n" in p.stdout,
              f"planted moves: itch_reactions printed {p.stdout}{p.stderr}")

        path.write_bytes(small_book())
        p = subprocess.run([directory / "itch_book", path, "SAMPLE"], capture_output=True, text=True)
        rows = [line.split() for line in p.stdout.splitlines() if re.match(r"\d\d:\d\d ", line)]
        check(len(rows) == 14 and all(r[1:] == ["10.0000", "100", "10.0500", "120", "0.0500"] for r in rows),
              f"small book: itch_book printed {p.stdout}{p.stderr}")
        check("average spread: $0.0500" in p.stdout, "small book: wrong average spread")
        p = subprocess.run([directory / "itch_book", path, "NOSUCH"], capture_output=True, text=True)
        check(p.returncode == 1, "itch_book accepted an unknown symbol")

        damaged = {
            "half a length field": good + b"\0",
            "length without message": good + b"\0\x13",
            "message cut short": good[:-3],
            "large file cut short": big[:-3],
        }
        for name, data in damaged.items():
            path.write_bytes(data)
            for program in READERS + CHECKERS:
                p = run(directory, program, path)
                check(p.returncode == 1, f"{name}: {program} exited with {p.returncode}")
            # No order of this symbol, so the viewer reads to the end.
            p = subprocess.run([directory / "itch_show_adds", path, "NOSUCH"], capture_output=True, text=True)
            check(p.returncode == 1, f"{name}: itch_show_adds exited with {p.returncode}")

    for text in failures:
        print("FAIL", text)
    print(f"{len(failures)} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
