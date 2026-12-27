# How fast can a full trading day be read?

[Back to the README](../README.md)

**Input:** NASDAQ TotalView-ITCH 5.0 sample file for 2019-01-30 (11.2 GB uncompressed, 368,366,634 messages).
**Machine:** Mac mini (Apple M4, 16 GB RAM), macOS, Apple clang 21, Release build.
**Method:** 10 rounds after a discarded warm-up; every round runs all readers once in random order. Times are wall-clock, shown as mean ± 95% confidence interval (Student t).

| Reader | Time (s) | Min to max (s) | M msg/s |
|---|---|---|---|
| gzip stream, `fread` per message | 13.46 ± 0.13 | 13.08 to 13.69 | 27.4 |
| `fread` per message | 13.39 ± 0.13 | 13.01 to 13.61 | 27.5 |
| `mmap`, whole file | 16.61 ± 0.15 | 16.26 to 16.85 | 22.2 |
| **8 MiB `read()` chunks** | **3.26 ± 0.01** | 3.25 to 3.30 | **113.0** |
| `cat` (no parsing) | 3.34 ± 0.02 | 3.32 to 3.38 | n/a |

Every reader returns the same message count. These programs only count messages; they do not maintain an order book. Raw timings are in `bench/results.csv`; `bench/results.json` records the commit, compiler, machine and SHA-256 of the input.

## What the data showed

1. **Reading in chunks is 4.1x faster.** The original loop makes about 737 million `fread` calls, two per message. Reading 8 MiB at a time and parsing from memory removes that cost.
2. **Decompression added no measurable time.** Paired by round, gzip minus uncompressed `fread` is 0.08 ± 0.10 s (95% CI), so no difference was detected here: `gunzip` runs in parallel in its own process.
3. **`mmap` is the slowest reader** for a single sequential pass on this machine. Page-fault cost is the likely cause, but it is not confirmed.
4. **`cat` is not the disk limit.** The chunked reader beats it by about 2% while also counting messages, so the true ceiling of the SSD is still unknown.

**Limits:** the intervals describe one session, and sessions differ by more than the intervals. Two days earlier, with a previous version of the readers, `mmap` took 15.69 ± 0.10 s and `fread` 13.63 ± 0.12 s (`bench/results_2026-12-23.csv`). The chunked reader was also the fastest then, by 4.2x, and `mmap` the slowest. The operating system file cache was not cleared between runs.

## The day at a glance

| Type | Message | Count |
|---|---|---|
| A | Add Order | 162,970,455 |
| D | Order Delete | 158,273,361 |
| U | Order Replace | 27,222,746 |
| E | Order Executed | 8,096,995 |
| X | Order Cancel | 4,669,874 |
| F | Add Order (MPID) | 1,725,898 |

There are about 20 new orders per execution; most orders are deleted before they trade.
