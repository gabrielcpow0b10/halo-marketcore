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
CHECKERS = ("itch_decode_check", "itch_lifetimes")
CHUNK = 8 << 20  # bytes per read() in itch_count_chunked


def frame(message):
    return struct.pack(">H", len(message)) + message


def run(directory, program, path):
    if program == "itch_count":
        with open(path, "rb") as f:
            return subprocess.run([directory / program], stdin=f, capture_output=True, text=True)
    return subprocess.run([directory / program, path], capture_output=True, text=True)


def counts(stdout):
    found = re.findall(r"^(\S)\s+(\d+)$", stdout, re.M)
    total = re.search(r"^total\s+(\d+) messages", stdout, re.M)
    return {kind: int(n) for kind, n in found}, int(total.group(1))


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

    for text in failures:
        print("FAIL", text)
    print(f"{len(failures)} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
