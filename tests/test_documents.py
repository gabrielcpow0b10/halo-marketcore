#!/usr/bin/env python3
"""Check that the numbers in the documents are the ones in results/ and bench/.

Each function below writes the lines of a document again from the saved files.
Every one of those lines must be in the document, letter by letter.
"""
import csv
import decimal
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "bench"))
import run_bench  # noqa: E402

DAYS = ("2019-01-30", "2019-07-30", "2025-12-09", "2026-06-12")
FIRST = DAYS[0]
RULES = {"1 µs": "25% in 0.1 s, 1 us", "10 µs": "25% in 0.1 s, 10 us", "30 µs": "25% in 0.1 s, 30 us",
         "100 µs": "25% in 0.1 s, 100 us", "300 µs": "25% in 0.1 s, 300 us", "1 ms": "25% eaten in 0.1 s"}
STAYS = "stays the whole minute"


def saved(table, day):
    return (ROOT / "results" / f"{table}_{day}.txt").read_text(encoding="utf-8")


def numbers(text, name):
    """The numbers of the first line that begins with a name."""
    line = next(line.strip() for line in text.splitlines() if line.strip().startswith(name))
    return re.findall(r"-?\d+(?:\.\d+)?", line[len(name):])


def short(number, digits=1):
    """A number with fewer digits. A half goes up, which format() does not promise."""
    return str(decimal.Decimal(number).quantize(decimal.Decimal(10) ** -digits, decimal.ROUND_HALF_UP))


def row(*cells):
    return "| " + " | ".join(cells) + " |"


# --- docs/passive-orders.md

def checked(day):
    """Executions of open stocks: all, at the best price, and of the first order in line."""
    text = saved("book", day)
    best, executions = numbers(text, "executed at the best price")[:2]
    return int(executions), int(best), int(numbers(text, "and first in line")[0])


def book():
    for day in DAYS:
        executions, best, first = checked(day)
        crossed, events = map(int, numbers(saved("book", day), "book locked or crossed")[:2])
        yield row(day, f"{executions:,}", "all" if best == executions else f"{best:,}",
                  f"{100 * first / executions:.2f}%", f"{crossed:,} of {events:,}")


def fills():
    for day in DAYS:
        text = saved("withdraw", day)
        filled, worse, after, half = numbers(text, STAYS)[:4]
        yield row(day, f"{int(text.split()[0]):,}", f"{filled}%", f"{worse}%", f"{after} ± {half}")


def reaction_time():
    for time, rule in RULES.items():
        yield row(time, *(" ± ".join(numbers(saved("withdraw", day), rule)[-2:]) for day in DAYS))


# --- docs/reactions.md

def reactions():
    for day in DAYS:
        text = saved("reactions", day)
        without, *rest = re.search(r"the same without (\S+) +\+?(\S+) \+/- (\S+)", text).groups()
        per_100 = [numbers(text, "extra for every 100 of them"), rest,
                   numbers(text, "the same, each nanosecond counted once")]
        every, rest, once = (" ± ".join(map(short, pair)) for pair in per_100)
        yield row(day, f"{int(numbers(text, 'trades:')[0]) / 1e6:.1f} million",
                  " ± ".join(numbers(text, "10 us to 1 ms")[-2:]), every, f"{rest} ({without})", once)


# --- docs/order-lifetimes.md

def lifetimes():
    text = saved("lifetimes", FIRST)
    for name, saved_as in {"Born (A + F + U)": "born", "Deleted": "deleted", "Replaced": "replaced",
                           "Fully executed": "executed"}.items():
        yield row(name, f"{int(numbers(text, saved_as)[0]):,}")
    limits = ("10 us", "100 us", "1 ms", "10 ms", "100 ms", "1 s", "2 s", "1 min")
    table = {day: saved("lifetimes", day).partition("A replaced order is the same order")[2] for day in DAYS}
    for limit in limits:
        ended = [x if x != "0.00" else "<0.01" for x in numbers(table[FIRST], limit)]
        yield row(limit.replace("us", "µs"), f"{ended[0]}%", f"{ended[1]}%")
    for limit in ("100 us", "1 ms", "100 ms", "1 s", "1 min"):
        yield row(limit.replace("us", "µs"), *(f"{numbers(table[day], limit)[0]}%" for day in DAYS))
    orders = {day: int(re.search(r"\((\d+) orders\)", table[day])[1]) for day in DAYS}
    yield row("Fully executed, at any time",
              *(f"{100 * int(numbers(saved('lifetimes', day), 'executed')[0]) / orders[day]:.1f}%" for day in DAYS))
    yield row("Orders", *(f"{orders[day]:,}" for day in DAYS))


def spikes():
    found = {}
    for day in DAYS:  # peak in ms, times the background, % of all orders, and stocks
        found[day] = re.findall(r"^ +([\d.]+) to [\d.]+ +[\d.]+ +([\d.]+) +([\d.]+)% +(\d+)",
                                saved("spikes", day), re.M)
    for peak, times, extra, stocks in found[FIRST][:10]:
        ms = round(float(peak) + 0.05)
        name = f"{ms} ms" if ms < 1000 else f"{ms // 1000} s"
        yield row(name, f"{int(short(times, 0)):,}", f"{extra}%", f"{int(stocks):,}")
        near = [[s[2] for s in found[day] if abs(float(s[0]) - float(peak)) <= 1] for day in DAYS]
        yield row(name, *(f"{same[0]}%" if same else "not in the top 20" for same in near))
    yield row("All 20 largest", *(f"{sum(float(s[2]) for s in found[day]):.1f}%" for day in DAYS))


# --- docs/reading-speed.md

READERS = {"gzip + fread": "gzip stream, `fread` per message", "fread": "`fread` per message",
           "mmap": "`mmap`, whole file", "chunked read": "8 MiB `read()` chunks", "cat (no parsing)": "`cat` (no parsing)"}


def seconds(name):
    times = {reader: [] for reader in READERS}
    with open(ROOT / "bench" / f"{name}.csv", newline="", encoding="utf-8") as f:
        for run in csv.DictReader(f):
            times[run["reader"]].append(float(run["seconds"]))
    return times


def interval(times):
    average, half = run_bench.mean_ci(times)
    return f"{average:.2f} ± {run_bench.show(half)}"


def reading_speed():
    messages = 368_366_634
    for reader, times in seconds("results").items():
        speed = messages * len(times) / sum(times) / 1e6
        yield row(READERS[reader], interval(times), f"{min(times):.2f} to {max(times):.2f}",
                  "n/a" if reader.startswith("cat") else f"{speed:.1f}")
    machines = [seconds(name) for name in ("results_m4_cold", "results_ryzen_cold", "results_ryzen")]
    for reader, name in READERS.items():
        yield row(name, *(interval(times[reader]) for times in machines))


# --- README.md

def readme():
    executions, _, first = (sum(day) for day in zip(*map(checked, DAYS)))
    yield (f"All {executions / 1e6:.1f} million executions checked on four days took place at the best price in the "
           f"book, and {100 * first / executions:.2f}% were of the first order in line")

    tables = [saved("withdraw", day) for day in DAYS]
    worse = [float(numbers(text, STAYS)[1]) for text in tables]
    orders = sum(int(text.split()[0]) for text in tables)
    yield (f"against the order in {min(worse):.0f} to {max(worse):.0f}% of the cases ({orders / 1e6:.1f} million "
           "simulated orders, four days)")

    benefit = {time: [float(numbers(text, RULES[time])[-2]) for text in tables] for time in RULES}
    left = [100 * slow / fast for slow, fast in zip(benefit["300 µs"], benefit["1 µs"])]
    yield f"At 300 µs, {min(left):.0f} to {max(left):.0f}% of the benefit at 1 µs is left"

    extra = [float(numbers(saved("reactions", day), "extra for every 100 of them")[0]) for day in DAYS]
    yield (f"about {(extra[0] + extra[1]) / 2:.0f} extra orders were withdrawn within a millisecond in 2019, "
           f"and about {extra[2]:.0f} in December 2025")

    disk = seconds("results_m4_cold")
    faster = sum(disk["fread"]) / sum(disk["chunked read"])
    yield (f"in {interval(disk['chunked read'])} s from the disk of a Mac mini, {faster:.0f} times faster than "
           "one read per message")


DOCUMENTS = {"README.md": [readme], "docs/passive-orders.md": [book, fills, reaction_time],
             "docs/reactions.md": [reactions], "docs/order-lifetimes.md": [lifetimes, spikes],
             "docs/reading-speed.md": [reading_speed]}


def main():
    lines = failures = 0
    for name, tables in DOCUMENTS.items():
        document = (ROOT / name).read_text(encoding="utf-8").replace("**", "")
        for table in tables:
            for line in table():
                lines += 1
                if line not in document:
                    failures += 1
                    print(f"FAIL {name} does not say: {line}")
    print(f"{lines} lines checked, {failures} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
