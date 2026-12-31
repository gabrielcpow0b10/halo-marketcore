#!/usr/bin/env python3
"""Compare every table of the analysis programs with the one of slow_engine.py.

usage: test_slow_engine.py <directory with the programs>
"""
import pathlib
import random
import re
import struct
import subprocess
import sys
import tempfile

import slow_engine
from slow_engine import CENT, CLOSE, MINUTE, MS, OPEN, SECOND, START, US


class Feed:
    """Writes messages and sorts them by time."""

    def __init__(self):
        self.messages, self.ref = [], 0

    def send(self, now, stock, kind, body):
        header = kind + struct.pack(">HH", stock, 0) + now.to_bytes(6, "big")
        self.messages.append((now, len(self.messages), header + body))

    def add(self, now, stock, buy, shares, price, firm=b""):
        self.ref += 1
        self.send(now, stock, b"F" if firm else b"A",
                  struct.pack(">QcI8sI", self.ref, b"B" if buy else b"S", shares, b"S%-7d" % stock, price) + firm)
        return self.ref

    def replace(self, now, stock, old, shares, price):
        self.ref += 1
        self.send(now, stock, b"U", struct.pack(">QQII", old, self.ref, shares, price))
        return self.ref

    def delete(self, now, stock, ref):
        self.send(now, stock, b"D", struct.pack(">Q", ref))

    def bytes(self):
        return b"".join(struct.pack(">H", len(m)) + m for _, _, m in sorted(self.messages))


def random_market(seed, start, stocks, seconds):
    """A made-up market that uses every kind of order message, in every state."""
    rng, feed = random.Random(seed), Feed()
    for stock in range(1, stocks + 1):
        live = {}  # reference -> [buy, price, shares]
        now, bid, pace = start, rng.randrange(100_000, 900_000, CENT), rng.choice([0.5, 1, 2]) * SECOND

        def take(ref, shares, live=live):
            live[ref][2] -= shares
            if live[ref][2] == 0:
                del live[ref]

        def near(buy, bid):  # most orders come to the best price, and a few cross it
            away = CENT * (min(int(rng.expovariate(1)), 5) - (rng.random() < 0.02))
            return bid - away if buy else bid + CENT + away

        while now < start + seconds * SECOND:
            pause = int(rng.expovariate(1) * pace)
            now += rng.choice([0, rng.randrange(20 * MS), pause, pause])
            bid += rng.choice([-CENT, CENT]) * (rng.random() < 0.01)
            buy, some = rng.random() < 0.5, rng.choice(list(live)) if live else None
            what = rng.choices("AEPXUDH", [45, 9, 1, 8, 12, 25, 0.5])[0] if len(live) >= 8 else "A"
            if what == "A":
                order = [buy, near(buy, bid), rng.choice([1, 100, 100, 200, 300, 500, 2_000, 9_000])]
                live[feed.add(now, stock, buy, order[2], order[1], rng.choice([b""] * 19 + [b"DEMO"]))] = order
            elif what == "E":  # somebody trades with several orders, one after another
                for _ in range(rng.choice([1, 2, 4, 8])):
                    line = [r for r in live if live[r][0] == buy]
                    if not line:
                        break
                    first = (max if buy else min)(line, key=lambda r: live[r][1])  # the oldest at the best price
                    ref = first if rng.random() < 0.95 else rng.choice(line)
                    price, shares = live[ref][1:]
                    shares = shares if rng.random() < 0.7 else rng.randint(1, shares)
                    if rng.random() < 0.05:
                        feed.send(now, stock, b"C", struct.pack(">QIQcI", ref, shares, 0, b"Y", price + CENT))
                    else:
                        feed.send(now, stock, b"E", struct.pack(">QIQ", ref, shares, 0))
                    take(ref, shares)
                    now += rng.randrange(1 + rng.choice([0, 2 * US, 60 * US, 2 * MS, 500 * MS]))
            elif what == "P":  # a trade with a hidden order
                price = bid + rng.choice([-CENT, 0, CENT // 2, CENT, 2 * CENT])
                feed.send(now, stock, b"P", struct.pack(">QcI8sIQ", 0, b"B", 100, b"", price, 0))
            elif what == "X":
                shares = rng.randint(1, live[some][2])
                feed.send(now, stock, b"X", struct.pack(">QI", some, shares))
                take(some, shares)
            elif what == "U":  # the new order goes to the back of the line
                buy, _, shares = live.pop(some)
                price = near(buy, bid)
                live[feed.replace(now, stock, some, shares, price)] = [buy, price, shares]
            elif what == "D":
                feed.delete(now, stock, some)
                del live[some]
            else:  # halted, paused, quotes only, or trading again
                state = rng.choice([b"H", b"P", b"Q", b"T", b"T", b"T"])
                feed.send(now, stock, b"H", b"S%-7d" % stock + state + b" LUDP")
        for ref in live:
            feed.delete(max(now, CLOSE), stock, ref)
    return feed.bytes()


def random_timers(seed):
    """Orders that wait any time between 1 us and 100 s, many between 5 and 20 ms, and
    eight groups with a timer. The one at 12 ms is hard to tell from the rest."""
    rng, feed = random.Random(seed), Feed()
    for stock in range(1, 13):
        feed.send(OPEN - SECOND, stock, b"R", b"S%-7d" % stock + bytes(20))
    # Wait in ms, how much it varies, number of orders, and number of stocks.
    timers = [(12.05, 0, 180, 12), (30, 0.05, 900, 12), (55.55, 0, 400, 12), (100.05, 0.3, 700, 3), (250, 0, 250, 1),
              (999.97, 1, 1100, 9), (5000, 2, 500, 12), (20_000, 8, 1300, 12)]
    waits = [(10 ** rng.uniform(3, 11), rng.randint(1, 12)) for _ in range(20_000)]
    waits += [(MS * rng.uniform(5, 20), rng.randint(1, 12)) for _ in range(15_000)]
    waits += [(limit, stock) for limit in slow_engine.LIMITS.values() for stock in (1, 2, 3)]  # exactly
    for wait, spread, orders, stocks in timers:
        waits += [(MS * rng.gauss(wait, spread), 1 + i % stocks) for i in range(orders)]
    for wait, stock in waits:
        born = OPEN + rng.randrange(3600 * SECOND)
        died = born + int(wait)
        ref = feed.add(born, stock, True, 100, 10_000)
        if rng.random() < 0.2:  # replaced on the way, but still the same order
            ref = feed.replace(rng.randint(born, died), stock, ref, 100, 10_000)
        how = rng.random()
        if how < 0.05:
            feed.send(died, stock, b"E", struct.pack(">QIQ", ref, 100, 0))
        elif how < 0.1:
            feed.send(died, stock, b"X", struct.pack(">QI", ref, 100))
        else:
            feed.delete(died, stock, ref)
    return feed.bytes()


NUMBER = r"([-+]?\d+(?:\.\d+)?)"


def row(*parts):
    """A line of a table, where # stands for a number and @ for the name of the row."""
    pattern = " +".join(parts).replace("#", NUMBER).replace("@", "(.*?)")
    return re.compile("^ *" + pattern + "$", re.M)


def expected(day):
    """For each program, the lines to look for and the values they must show."""
    orders, whole, spikes = slow_engine.spikes(day)
    results = slow_engine.simulated_orders(day)
    yield "itch_lifetimes", row(r"([a-z ]+)", r"(\d+)"), slow_engine.endings(day)
    yield "itch_lifetimes", row(r"(\d+ \w+)", "#%", "#%", "#%"), list(slow_engine.lifetimes(day))
    yield "itch_book", row("@", "# of", "#", "#%"), list(slow_engine.book_checks(day))
    yield "itch_spikes", row("# orders, # spikes found"), [orders]
    yield "itch_spikes", row("# of them peak at a whole millisecond; chance alone would give about #"), [whole]
    yield "itch_spikes", row("# to", "#", "#", "#", "#%", "#", r"(\w.*)"), spikes
    for moves in (False, True):
        title, bands, per_100, most = slow_engine.reactions(day, moves)
        yield "itch_reactions", row(f"({title[0]}): #, at # different nanoseconds. Withdrawals: #"), [title]
        yield "itch_reactions", row("@", "#%", "#%", r"# \+/-", "#"), bands
        yield "itch_reactions", row("@", r"# \+/-", "# orders"), per_100
        yield "itch_reactions", row(r"\((\w+) has the most: #% of them\)"), [most]
    yield "itch_fills", row("@", "#", "#%", "#%", "#", "#"), list(slow_engine.fills(results))
    yield "itch_withdraw", row("@", "#%", "#%", r"# \+/-", "#", r"# \+/-", "#"), list(slow_engine.withdraw(results))


def same(printed, computed):
    """Names must be equal, and numbers equal up to the last printed digit."""
    if isinstance(computed, str):
        return printed.strip() == computed
    digits = len(printed.partition(".")[2])
    return abs(float(printed) - computed) <= 0.5 * 10**-digits + 1e-9


def main():
    directory, failures, compared = pathlib.Path(sys.argv[1]), 0, 0
    # Many stocks; only two, so that the newest order of the day is often the one
    # in front of ours; and the end of a session, when some are never judged.
    days = {"many stocks": random_market(1, START - MINUTE, 16, 2400),
            "two stocks": random_market(2, START - MINUTE, 2, 9000),
            "end of the session": random_market(3, CLOSE - 25 * MINUTE, 16, 2400),
            "timers": random_timers(4)}
    with tempfile.TemporaryDirectory() as tmp:
        path, csv = pathlib.Path(tmp) / "day.itch", pathlib.Path(tmp) / "histogram.csv"
        for name, data in days.items():
            path.write_bytes(data)
            day, printed, used = slow_engine.Day(data), {}, {}
            for program, pattern, rows in expected(day):
                if program not in printed:
                    extra = [csv] if program == "itch_lifetimes" else []
                    p = subprocess.run([directory / program, path, *extra], capture_output=True, text=True)
                    printed[program] = p.stdout
                    failures += p.returncode != 0
                # The two tables of itch_reactions look the same, one after the other.
                found = pattern.findall(printed[program])
                first = used.get((program, pattern), 0)
                used[program, pattern] = first + len(rows)
                found = found[first:first + len(rows)]
                compared += len(rows)
                for got, want in zip(found + [()] * len(rows), rows):
                    got = got if isinstance(got, tuple) else (got,)
                    if len(got) != len(want) or not all(map(same, got, want)):
                        failures += 1
                        print(f"FAIL {name}, {program}: printed {got}, expected {want}")
            bins = [tuple(map(int, line.split(","))) for line in csv.read_text().splitlines()[1:]]
            compared += len(bins)
            if bins != slow_engine.histogram(day):
                failures += 1
                print(f"FAIL {name}: different histogram")
    print(f"{compared} rows compared, {failures} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
