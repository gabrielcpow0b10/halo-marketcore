#!/usr/bin/env python3
"""Write a small synthetic ITCH 5.0 file, to try the programs without a download.

usage: make_sample.py <output> [--orders N] [--seed S]

The orders are random. The file has the right format but says nothing about
any real market.
"""
import argparse
import random
import struct

OPEN, CLOSE = 34_200 * 10**9, 57_600 * 10**9  # 9:30 and 16:00, ns since midnight


def header(kind, time):
    """Type, stock locate, tracking number and 6-byte timestamp."""
    return kind + struct.pack(">HH", 1, 0) + time.to_bytes(6, "big")


def messages(orders, seed):
    """All messages of a made-up session, sorted by time."""
    rng = random.Random(seed)
    out = []
    ref = 0

    def emit(time, step, order, message):
        out.append((time, order, step, message))

    for i in range(orders):
        ref += 1
        born = rng.randrange(OPEN, CLOSE - 1)
        died = min(CLOSE, born + 1 + int(10 ** rng.gauss(9, 1.5)))
        shares = 100 * rng.randint(1, 5)
        price = rng.randint(900_000, 1_100_000)  # four implied decimals
        kind, mpid = (b"F", b"DEMO") if rng.random() < 0.02 else (b"A", b"")
        emit(born, 0, i, header(kind, born)
             + struct.pack(">QcI8sI", ref, rng.choice([b"B", b"S"]), shares, b"SAMPLE  ", price)
             + mpid)
        middle = (born + died) // 2
        if rng.random() < 0.15:
            old, ref = ref, ref + 1
            emit(middle, 1, i, header(b"U", middle) + struct.pack(">QQII", old, ref, shares, price))
        if shares > 100 and rng.random() < 0.05:
            emit(middle, 2, i, header(b"X", middle) + struct.pack(">QI", ref, 100))
            shares -= 100
        if rng.random() < 0.05:
            emit(died, 3, i, header(b"E", died) + struct.pack(">QIQ", ref, shares, i))
        else:
            emit(died, 3, i, header(b"D", died) + struct.pack(">Q", ref))
    out.sort(key=lambda m: m[:3])
    yield header(b"S", OPEN) + b"Q"
    for _, _, _, message in out:
        yield message
    yield header(b"S", CLOSE) + b"M"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("output")
    ap.add_argument("--orders", type=int, default=20_000)
    ap.add_argument("--seed", type=int, default=1)
    args = ap.parse_args()
    with open(args.output, "wb") as f:
        for message in messages(args.orders, args.seed):
            f.write(struct.pack(">H", len(message)) + message)


if __name__ == "__main__":
    main()
