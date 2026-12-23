# halo-marketcore

A C++20 engine for NASDAQ TotalView-ITCH 5.0 market data, built around two ideas:

- **Every performance number carries error bars.** Claims come from repeated, controlled runs, not single measurements.
- **Every run is reproducible.** The goal is deterministic replay, where the same input always produces the same state.

**Status:** early stage. The current code reads a full trading day at the message level; the order book comes next.

## First experiment: how fast can we read a full trading day?

**Input:** NASDAQ TotalView-ITCH 5.0 sample file for 2019-01-30 (11.2 GB uncompressed, 368,366,634 messages).
**Machine:** Mac mini (Apple M4, 16 GB RAM), macOS, Apple clang 21, Release build.

| Reader | Time (s) | Throughput (M msg/s) |
|---|---|---|
| `itch_count`, gzip stream, `fread` per message | 13.05 | 28.2 |
| `itch_count`, uncompressed, `fread` per message | 12.87 / 12.94 | 28.6 / 28.5 |
| `itch_count_mmap`, whole file mapped | 16.12 / 15.84 | 22.8 / 23.3 |
| `itch_count_chunked`, 8 MiB `read()` calls | **3.24 / 3.50** | **113.5 / 105.2** |
| `cat file > /dev/null` (disk reference) | 3.31 / 3.30 | n/a |

*Preliminary: two runs per configuration, no confidence intervals yet. Every reader produces the same per-type counts.*

### What the data showed

1. **Decompression was not the bottleneck.** Removing gzip barely changed the time (13.05 s to 12.9 s).
2. **The disk was not the bottleneck either.** `cat` reads the whole file in 3.3 s (about 3.4 GB/s).
3. **The cost was in the reading loop:** roughly 737 million `fread` calls, two per message. Reading 8 MiB at a time and parsing from memory brings the counter down to disk speed, about 4x faster.
4. **`mmap` was slower** than buffered `fread` for a single sequential pass on this machine. Page-fault cost is the likely cause, but it is not confirmed yet.

### The day at a glance

| Type | Message | Count |
|---|---|---|
| A | Add Order | 162,970,455 |
| D | Order Delete | 158,273,361 |
| U | Order Replace | 27,222,746 |
| E | Order Executed | 8,096,995 |
| X | Order Cancel | 4,669,874 |
| F | Add Order (MPID) | 1,725,898 |

There are about 20 new orders per execution; most orders are deleted before they trade.

## Build

~~~
cmake -B build
cmake --build build
~~~

## Data

Market data is not included in this repository. Download the sample file `01302019.NASDAQ_ITCH50.gz` (4.8 GB) from NASDAQ's public ITCH samples at https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/ and place it in `data/`.

## Run

~~~
gunzip -k data/01302019.NASDAQ_ITCH50.gz
./build/itch_count < data/01302019.NASDAQ_ITCH50
./build/itch_count_mmap data/01302019.NASDAQ_ITCH50
./build/itch_count_chunked data/01302019.NASDAQ_ITCH50
~~~

## Roadmap

- [ ] Benchmark harness: N runs per configuration, mean with 95% confidence interval, randomized run order
- [ ] Add Order parser, then a full order book (A, F, E, C, X, D, U)
- [ ] Correctness tests (GoogleTest)
- [ ] Deterministic replay with SHA-256 state hashes
- [ ] Per-event latency (p50 / p99 / p99.9) on a dedicated Linux machine
