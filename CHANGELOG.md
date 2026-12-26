# Changelog

## Unreleased

- `itch_spikes` searches for lifetimes that are far more common than their neighbours, and counts the stocks behind each one.

## 0.1.0 (2026-12-25)

First tagged version.

- Three readers for ITCH 5.0 files (`fread`, `mmap`, 8 MiB `read()` chunks) and a randomized benchmark with 95% confidence intervals.
- Decoders for the seven order messages: A, F, E, C, X, D and U.
- An order lifetime tracker, and the lifetimes of every order on 2019-01-30.
- Every program reports damaged or incomplete input and exits with an error.
- A synthetic sample generator, tests, and CI on Linux and macOS.

Not included yet: the order book.
