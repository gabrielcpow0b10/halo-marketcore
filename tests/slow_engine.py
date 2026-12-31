"""A second implementation of the analysis programs, in plain Python.

It shares no code with the C++ programs and works in another way: it keeps the
whole day in memory and looks things up, instead of following them in one pass.
That is far too slow for a real day, but on the small random days of the tests
both must give the same tables.
"""
import bisect
import collections
import math
import statistics
import struct

US, MS, SECOND = 10**3, 10**6, 10**9
MINUTE = 60 * SECOND
OPEN, CLOSE = (9 * 60 + 30) * MINUTE, 16 * 60 * MINUTE
START, STOP = OPEN + 5 * MINUTE, CLOSE - 5 * MINUTE  # nothing is measured outside
CENT = 100  # prices have four implied decimals

Change = collections.namedtuple("Change", "what buy price shares place next", defaults=(None, 0, 0, 0, None))


def mean(values):
    return sum(values) / len(values) if values else 0


def percent(part, whole):
    return 100 * part / whole if whole else 0


class Order:
    def __init__(self, buy, price, shares, place, born, first_born):
        self.buy, self.price, self.shares, self.place = buy, price, shares, place
        self.born, self.first_born = born, first_born  # a replacement keeps the first


class Stock:
    """What each message did to one stock, and its best prices after it."""

    def __init__(self):
        self.name, self.status, self.live = "", "open", {}
        self.times, self.places, self.changes, self.tops = [], [], [], []
        self.trades, self.moves, self.withdrawals = [], [], []  # which of its messages

    def line(self, buy, price):
        return [o for o in self.live.values() if o.buy == buy and o.price == price]

    def first_place(self, buy, price):
        """Who is first in line at a price: the earliest message, or None."""
        return min((o.place for o in self.line(buy, price)), default=None)

    def best(self, buy):
        prices = [o.price for o in self.live.values() if o.buy == buy]
        return (max if buy else min)(prices) if prices else None

    def top(self):
        """Best bid, best ask, and the shares waiting at each."""
        bid, ask = self.best(True), self.best(False)
        return bid, ask, sum(o.shares for o in self.line(True, bid)), sum(o.shares for o in self.line(False, ask))


class Day:
    def __init__(self, data):
        self.stocks = collections.defaultdict(Stock)
        self.ended = []  # how, life of the reference, life of the whole chain, stock
        self.born = self.alive = self.most_alive = 0
        self.checks = {"open": collections.Counter(), "stopped": collections.Counter()}
        at = place = 0
        while at < len(data):
            size, = struct.unpack_from(">H", data, at)
            self.read(place, data[at + 2:at + 2 + size])
            at, place = at + 2 + size, place + 1

    def read(self, place, m):
        kind, number, now = chr(m[0]), int.from_bytes(m[1:3], "big"), int.from_bytes(m[5:11], "big")
        s = self.stocks[number]
        if kind == "R":
            s.name = m[11:19].decode().strip()
        if kind == "H":
            if m[19:20] != b"T":
                s.status = "stopped"
            elif s.status == "stopped":
                s.status = "opening"
        if kind not in "AFECXDUP":
            return
        before = s.tops[-1] if s.tops else (None, None, 0, 0)
        checks = self.checks["open" if s.status == "open" else "stopped"]
        session = OPEN <= now < CLOSE
        done = []
        if kind in "AF":
            ref, side, shares, name, price = struct.unpack_from(">QcI8sI", m, 11)
            s.name = s.name or name.decode().strip()
            self.add(s, ref, Order(side == b"B", price, shares, place, now, now))
            done = [Change("new", side == b"B", price)]
        elif kind == "P":  # the price of a trade with a hidden order
            done = [Change("hidden", price=struct.unpack_from(">I", m, 32)[0])]
        else:
            ref, = struct.unpack_from(">Q", m, 11)
            o = s.live[ref]
            shares = struct.unpack_from(">I", m, 19)[0] if kind in "ECX" else o.shares
            if kind == "E" and session:
                best = o.price == s.best(o.buy)
                checks.update(executions=1, best=best, first=best and o.place == s.first_place(o.buy, o.price))
            o.shares -= shares
            if o.shares == 0:
                del s.live[ref]
                self.alive -= 1
                how = {"E": "executed", "C": "executed", "X": "cancelled", "D": "deleted", "U": "replaced"}[kind]
                self.ended.append((how, now - o.born, now - o.first_born, number))
            if kind == "E":
                done = [Change("served", o.buy, o.price, shares, o.place, s.first_place(o.buy, o.price))]
            elif kind != "C":  # C has its own price, so it says nothing about the line
                done = [Change("left", o.buy, o.price, shares, o.place)]
            if kind == "U":
                ref, shares, price = struct.unpack_from(">QII", m, 19)
                self.add(s, ref, Order(o.buy, price, shares, place, now, o.first_born))
                done.append(Change("new", o.buy, price))
            if kind in "DU" and now - o.born >= 100 * MS:
                s.withdrawals.append(len(s.times))
        top = s.top()
        if kind in "ECP":
            s.trades.append(len(s.times))
        if top[:2] != before[:2]:
            s.moves.append(len(s.times))
        s.times.append(now)
        s.places.append(place)
        s.changes.append(done)
        s.tops.append(top)
        if kind != "P":
            crossed = None not in top[:2] and top[0] >= top[1]
            if session:
                checks.update(events=1, crossed=crossed)
            if s.status == "opening" and not crossed:
                s.status = "open"

    def add(self, stock, ref, order):
        stock.live[ref] = order
        self.born += 1
        self.alive += 1
        self.most_alive = max(self.most_alive, self.alive)


# --- itch_lifetimes

LIMITS = {"10 us": 10 * US, "100 us": 100 * US, "1 ms": MS, "10 ms": 10 * MS, "100 ms": 100 * MS,
          "1 s": SECOND, "2 s": 2 * SECOND, "1 min": MINUTE}


def endings(day):
    how = collections.Counter(e[0] for e in day.ended)
    return [("born", day.born), *((name, how[name]) for name in ("executed", "cancelled", "deleted", "replaced")),
            ("alive at the end", day.alive), ("most alive at once", day.most_alive)]


def lifetimes(day):
    """Two tables: each reference is an order, and a replaced order is the same order."""
    chains = [(how, life) for how, _, life, _ in day.ended if how != "replaced"]
    for ended, orders in ([(how, life) for how, life, _, _ in day.ended], day.born), (chains, len(chains)):
        for name, limit in LIMITS.items():
            short = collections.Counter(how == "executed" for how, life in ended if life < limit)
            yield name, *(percent(n, orders) for n in (short[False], short[True], short[False] + short[True]))


def histogram(day):
    """One bin below 1 us, and then 20 per factor of ten."""
    edges = [0] + [round(10 ** (3 + i / 20)) for i in range(221)]
    count = collections.Counter()
    for how, _, life, _ in day.ended:
        if how != "replaced":
            count[bisect.bisect_right(edges, life) - 1, how == "executed"] += 1
    return [(edges[i], edges[i + 1], count[i, False], count[i, True]) for i in range(220 + 1)]


# --- itch_book

def book_checks(day):
    for c in day.checks["open"], day.checks["stopped"]:
        yield "executed at the best price", c["best"], c["executions"], percent(c["best"], c["executions"])
        yield "and first in line", c["first"], c["executions"], percent(c["first"], c["executions"])
        yield "book locked or crossed", c["crossed"], c["events"], percent(c["crossed"], c["events"])


# --- itch_spikes

Spike = collections.namedtuple("Spike", "peak first end background extra")


def spikes(day):
    """Bins of 0.1 ms, from 5 ms to 30 s, with far more orders than their surroundings."""
    bins, last = collections.Counter(), 300_000
    withdrawn = [(life // (100 * US), stock) for how, _, life, stock in day.ended if how in ("cancelled", "deleted")]
    bins.update(b for b, _ in withdrawn if b < last)
    orders, found, at = sum(how != "replaced" for how, *_ in day.ended), [], 50

    def surroundings(b):  # the higher median of the 100 bins on each side, past a gap
        far = range(max(10, b // 1000) + 1, max(10, b // 1000) + 101)
        sides = [bins[b - d] for d in far if b >= d], [bins[b + d] for d in far if b + d < last]
        return max(statistics.median_high(side) if side else 0 for side in sides)

    while at < last:
        if bins[at] <= 10:  # never enough, whatever is around it
            at += 1
            continue
        usual = surroundings(at)

        def high(b):
            return bins[b] > 2 * usual and bins[b] > usual + 10 * math.sqrt(usual + 1)

        if not high(at):
            at += 1
            continue
        end, b = at + 1, at
        while b < last and b < end + max(2, at // 1000):  # short dips do not split a spike
            if high(b):
                end = b + 1
            b += 1
        peak = max(range(at, b), key=lambda i: bins[i])
        found.append(Spike(peak, at, end, usual, sum(bins[i] - usual for i in range(at, end))))
        at = end
    found.sort(key=lambda s: -s.extra)
    rows = []
    for s in found[:20]:
        stocks = collections.Counter(stock for b, stock in withdrawn if s.first <= b < s.end)
        top = sorted(stocks, key=lambda i: (-stocks[i], -i))[:3]
        largest = " ".join(f"{day.stocks[i].name} {percent(stocks[i], sum(stocks.values())):.0f}%" for i in top)
        rows.append((s.peak / 10, (s.peak + 1) / 10, (s.end - s.first) / 10, bins[s.peak] / max(1, s.background),
                     percent(s.extra, orders), len(stocks), largest))
    return (orders, len(found)), (sum(s.peak % 10 in (0, 9) for s in found), 0.2 * len(found)), rows


# --- itch_reactions

BANDS = {"under 10 us": (0, 10 * US), "10 us to 100 us": (10 * US, 100 * US), "100 us to 1 ms": (100 * US, MS),
         "1 ms to 10 ms": (MS, 10 * MS), "10 ms to 100 ms": (10 * MS, 100 * MS), "10 us to 1 ms": (10 * US, MS)}


def ratio(pairs):
    """Sum of the first numbers over the sum of the second, and half its 95% interval.

    Each pair is one stock. A stock is one unit, since its orders move together."""
    whole = sum(b for _, b in pairs)
    value = sum(a for a, _ in pairs) / whole
    return value, 1.96 * math.sqrt(sum((a - value * b) ** 2 for a, b in pairs)) / whole


class Around:
    """The withdrawals of one stock, and how far each was from the nearest event."""

    def __init__(self, stock, moves):
        events = stock.moves if moves else stock.trades
        self.name, self.withdrawals, self.after, self.before = stock.name, 0, [], []
        for w in stock.withdrawals:
            now, at = stock.times[w], bisect.bisect_left(events, w)
            if not START <= now < STOP or w in events[at:at + 1]:
                continue  # one that moves the price is the event itself
            self.withdrawals += 1
            self.after += [now - stock.times[e] for e in events[at - 1:at]]
            self.before += [stock.times[e] - now for e in events[at:at + 1]]
        times = [stock.times[e] for e in events if START <= stock.times[e] < STOP]
        self.events, self.moments = len(times), len(set(times))

    def within(self, band):
        low, high = BANDS[band]
        return [sum(low <= d < high for d in distances) for distances in (self.after, self.before)]

    def extra(self, band):
        after, before = self.within(band)
        return after - before


def reactions(day, moves):
    """Withdrawals just after an event against those just before one. The events are
    changes of the best price if moves is true, and trades if not."""
    stocks = [Around(day.stocks[number], moves) for number in sorted(day.stocks)]
    title = "changes of the best price" if moves else "trades"
    most = max(stocks, key=lambda s: s.events)
    whole = sum(s.withdrawals for s in stocks)
    events = sum(s.events for s in stocks)
    bands = []
    for band in BANDS:
        value, half = ratio([(s.extra(band), s.withdrawals) for s in stocks])
        after, before = (sum(n) for n in zip(*(s.within(band) for s in stocks)))
        bands.append((band, percent(after, whole), percent(before, whole), 100 * value, 100 * half))
    band = "10 us to 1 ms"
    per_100 = {"extra for every 100 of them": [(s.extra(band), s.events) for s in stocks],
               "the same without " + most.name: [(s.extra(band), s.events) for s in stocks if s is not most],
               "the same, each nanosecond counted once": [(s.extra(band), s.moments) for s in stocks]}
    return ((title, events, sum(s.moments for s in stocks), whole), bands,
            [(name, *(100 * x for x in ratio(pairs))) for name, pairs in per_100.items()],
            (most.name, percent(most.events, events)))


# --- itch_fills and itch_withdraw

WAIT, JUDGE = MINUTE, 10 * SECOND  # one minute in line, and judged 10 s after a fill

# When does a simulated order leave the line? After a timer, or some time (late)
# after that % of the shares in front was withdrawn (left) or executed (eaten).
Rule = collections.namedtuple("Rule", "timer left eaten within late generous", defaults=(0, 0, 0, 0, MS, False))
RULES = {
    "stays the whole minute": Rule(),
    "timer, 0.1 s": Rule(timer=100 * MS),
    "timer, 1 s": Rule(timer=SECOND),
    "timer, 5 s": Rule(timer=5 * SECOND),
    "timer, 20 s": Rule(timer=20 * SECOND),
    "25% in front left": Rule(left=25),
    "50% in front left": Rule(left=50),
    "75% in front left": Rule(left=75),
    "50% left, 10 ms late": Rule(left=50, late=10 * MS),
    "50% left, 100 ms late": Rule(left=50, late=100 * MS),
    "25% eaten in 0.1 s": Rule(eaten=25, within=100 * MS),
    "50% eaten in 0.1 s": Rule(eaten=50, within=100 * MS),
    "25% eaten in 1 s": Rule(eaten=25, within=SECOND),
    "50% eaten in 1 s": Rule(eaten=50, within=SECOND),
    "50% eaten, any speed": Rule(eaten=50, within=WAIT),
    "25% in 0.1 s, 1 us": Rule(eaten=25, within=100 * MS, late=US),
    "25% in 0.1 s, 10 us": Rule(eaten=25, within=100 * MS, late=10 * US),
    "25% in 0.1 s, 30 us": Rule(eaten=25, within=100 * MS, late=30 * US),
    "25% in 0.1 s, 100 us": Rule(eaten=25, within=100 * MS, late=100 * US),
    "25% in 0.1 s, 300 us": Rule(eaten=25, within=100 * MS, late=300 * US),
    "generous rule": Rule(generous=True),
}
Result = collections.namedtuple("Result", "stock ahead opposite filled cents")


def story(s, begin, joined, buy, price):
    """All that happens in one minute to an order of ours at the back of the line.

    F: somebody behind it was served, or somebody paid its price or a worse one.
    S: shares in front of it were served. s: the same, and nobody is in front now.
    L: shares in front of it left."""
    def reaches(other):
        return other <= price if buy else other >= price

    first_behind = s.places[begin] if begin < len(s.places) else 0
    for at in range(begin, bisect.bisect_left(s.times, joined + WAIT)):
        for c in s.changes[at]:
            ahead = c.price == price and c.place < first_behind
            if c.what == "hidden" or (c.what == "new" and c.buy != buy):
                if reaches(c.price):
                    yield s.times[at], "F", 0
            elif c.what == "served" and c.buy == buy:
                if ahead:
                    yield s.times[at], "S" if c.next is not None and c.next < first_behind else "s", c.shares
                elif reaches(c.price):
                    yield s.times[at], "F", 0
            elif c.what == "left" and c.buy == buy and ahead:
                yield s.times[at], "L", c.shares


def filled_at(events, joined, ahead, rule):
    """When the order was filled, or None."""
    leaves, left, served = joined + rule.timer if rule.timer else None, 0, []
    for now, what, shares in events:
        if leaves is not None and now >= leaves:
            return None
        if what == "F" or (what == "s" and rule.generous):
            return now
        if leaves is None and what == "L" and rule.left:
            left += shares
            if 100 * left >= rule.left * ahead:
                leaves = now + rule.late
        if leaves is None and what in "Ss" and rule.eaten:
            served.append((now, shares))
            if 100 * sum(n for t, n in served if t > now - rule.within) >= rule.eaten * ahead:
                leaves = now + rule.late
    return None


def simulated_orders(day):
    """The results of every simulated order under every rule."""
    results = collections.defaultdict(list)
    for number, s in day.stocks.items():
        last = max((t for t in s.times if t < CLOSE), default=0)

        def top(now, s=s):  # the book is still until the next message
            i = bisect.bisect_left(s.times, now)
            return s.tops[i - 1] if i else (None, None, 0, 0)

        # Each stock has its own first moment, and then one more every 70 s.
        for joined in range(START + number * 1_000_003_579 % (WAIT + JUDGE), STOP, WAIT + JUDGE):
            bid, ask, *shares = top(joined)
            if joined > last or bid is None or ask is None or ask - bid != CENT:
                continue
            for buy, price, ahead, opposite in (True, bid, *shares), (False, ask, *reversed(shares)):
                events = list(story(s, bisect.bisect_left(s.times, joined), joined, buy, price))
                for name, rule in RULES.items():
                    when = filled_at(events, joined, ahead, rule)
                    judged = joined + WAIT if when is None else when + JUDGE
                    bid_then, ask_then, *_ = top(judged)
                    if judged > last or bid_then is None or ask_then is None:
                        continue  # nobody could tell how it ended
                    move = (bid_then + ask_then) / 2 - ((bid + ask) / 2 if when is None else price)
                    cents = (move if buy else -move) / CENT
                    results[name].append(Result(number, ahead, opposite, when is not None, cents))
    return results


def fills(results):
    stays = results["stays the whole minute"]

    def row(name, orders):
        done = [r.cents for r in orders if r.filled]
        return (name, len(orders), percent(len(done), len(orders)), 100 * mean([c < 0 for c in done]), mean(done),
                mean([r.cents for r in orders if not r.filled]))

    sizes = {"up to 100": (0, 100), "101 to 500": (100, 500), "501 to 2000": (500, 2000),
             "2001 to 10000": (2000, 10_000), "over 10000": (10_000, math.inf)}
    for name, (low, high) in sizes.items():
        yield row(name, [r for r in stays if low < r.ahead <= high])
    for i, name in enumerate(("under 20%", "20% to 40%", "40% to 60%", "60% to 80%", "over 80%")):
        yield row(name, [r for r in stays if min(4, 5 * r.ahead // (r.ahead + r.opposite)) == i])
    yield row("all", stays)
    yield row("generous rule", results["generous rule"])


def withdraw(results):
    def pulls(orders):  # how much each stock moves the mean
        done = [r for r in orders if r.filled]
        average, pull = mean([r.cents for r in done]), collections.Counter()
        for r in done:
            pull[r.stock] += (r.cents - average) / len(done)
        return average, pull

    def half(values):
        return 1.96 * math.sqrt(sum(v * v for v in values))

    stay, stay_pull = pulls(results["stays the whole minute"])
    for name in RULES:
        if name != "generous rule":
            done = [r.cents for r in results[name] if r.filled]
            average, pull = pulls(results[name])
            both = [pull[s] - stay_pull[s] for s in {*pull, *stay_pull}]
            yield (name, percent(len(done), len(results[name])), 100 * mean([c < 0 for c in done]),
                   average, half(pull.values()), average - stay, half(both))
