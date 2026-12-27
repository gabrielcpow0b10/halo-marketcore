# halo-marketcore

[![CI](https://github.com/gabrielcpow0b10/halo-marketcore/actions/workflows/ci.yml/badge.svg)](https://github.com/gabrielcpow0b10/halo-marketcore/actions/workflows/ci.yml)

A C++20 engine for NASDAQ TotalView-ITCH 5.0 market data, built around two ideas:

- **Every performance number carries error bars.** Claims come from repeated, controlled runs, not single measurements.
- **Every run is reproducible.** The goal is deterministic replay, where the same input always produces the same state.

**Status:** early stage. The current code decodes every order message of a full trading day and follows each order from birth to death; the order book comes next.

## First experiment: how fast can we read a full trading day?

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

### What the data showed

1. **Reading in chunks is 4.1x faster.** The original loop makes about 737 million `fread` calls, two per message. Reading 8 MiB at a time and parsing from memory removes that cost.
2. **Decompression added no measurable time.** Paired by round, gzip minus uncompressed `fread` is 0.08 ± 0.10 s (95% CI), so no difference was detected here: `gunzip` runs in parallel in its own process.
3. **`mmap` is the slowest reader** for a single sequential pass on this machine. Page-fault cost is the likely cause, but it is not confirmed.
4. **`cat` is not the disk limit.** The chunked reader beats it by about 2% while also counting messages, so the true ceiling of the SSD is still unknown.

**Limits:** the intervals describe one session, and sessions differ by more than the intervals. Two days earlier, with a previous version of the readers, `mmap` took 15.69 ± 0.10 s and `fread` 13.63 ± 0.12 s (`bench/results_2026-12-23.csv`). The chunked reader was also the fastest then, by 4.2x, and `mmap` the slowest. The operating system file cache was not cleared between runs.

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

## Second experiment: how long do orders live?

Every order of the day is followed from birth to death (`itch_lifetimes`). The books balance exactly:

| | Orders |
|---|---|
| Born (A + F + U) | 191,919,099 |
| Deleted | 158,273,361 |
| Replaced | 27,222,746 |
| Fully executed | 6,422,992 |
| Unaccounted for | 0 |

![Histogram and running total of order lifetimes](results/lifetimes_2019-01-30.png)

Share of all orders that ended within a given time. Here a replaced order counts as the same order (164,696,353 orders):

| Lived less than | Withdrawn | Executed |
|---|---|---|
| 10 µs | <0.01% | 0.01% |
| 100 µs | 7.33% | 0.16% |
| 1 ms | 12.71% | 0.44% |
| 10 ms | 20.86% | 0.65% |
| 100 ms | 31.78% | 0.86% |
| 1 s | 49.82% | 1.31% |
| 2 s | 58.11% | 1.56% |
| 1 min | 88.43% | 3.29% |

- **Half of all orders are withdrawn within about one second.** Only 3.9% end fully executed.
- **Almost nothing is withdrawn in under 10 µs, but 7.3% is withdrawn in under 100 µs.** The fastest reactions appear between those two limits.
- **The choice of definition matters little.** If every replace starts a new order, the 2 s figure is 59.31% instead of 58.11%.

### Hidden timers

The histogram has narrow spikes. To avoid picking them by eye, `itch_spikes` searches every 0.1 ms bin from 5 ms to 30 s for lifetimes that are far more common than their neighbours. It is not told where to look.

![Order lifetimes drawn as an emission spectrum](results/spectrum_2019-01-30.png)

The 20 largest spikes, drawn like the light of an atom. Position is the lifetime, from
10 ms to 20 s on a log scale. Brighter lines stand out more from their surroundings, and
color only follows position.

It finds 199 spikes, and **147 of them peak at a whole millisecond; chance alone would give about 40.** The ten largest:

| Peak near | Times the background | Extra orders, % of all | Stocks |
|---|---|---|---|
| 30 ms | 102 | 1.69% | 5,037 |
| 20 s | 4,081 | 1.28% | 4,994 |
| 50 ms | 76 | 0.61% | 4,320 |
| 500 ms | 20 | 0.46% | 4,302 |
| 100 ms | 40 | 0.43% | 4,667 |
| 1 s | 12 | 0.38% | 5,293 |
| 300 ms | 95 | 0.28% | 3,802 |
| 25 ms | 17 | 0.25% | 3,106 |
| 5 s | 69 | 0.20% | 5,292 |
| 2 s | 46 | 0.17% | 6,088 |

- **These look like timers:** programs that withdraw an order after a fixed wait. An order can also carry its own expiry time ([time in force](https://pages.stern.nyu.edu/jhasbrou/STPP/STPPindex.html)), which would look the same here. That is a reading of the pattern; the data shows the times, not the reasons.
- **Each spike is spread over thousands of stocks.** No stock holds more than 6% of any of these ten. This does not tell how many firms are behind them, because one firm can run the same program on every stock.
- **Not every spike is a round number.** Smaller ones near 2.503 s and 6.025 s have no explanation here.

The histogram also has a spike near 6.5 hours, the length of the regular session (9:30 to 16:00), as if orders placed at the open were withdrawn at the close.

The 20 largest spikes are in `results/spikes_2019-01-30.txt`. A bin counts as a spike if it has more than twice the orders of its surroundings, and at least 10 standard deviations of counting noise above them.

**Limits:** these numbers are for one trading day; two more days are compared below. All stocks and all hours are pooled. An order that was partly executed and then deleted counts as withdrawn. The data does not say who sent an order or why.

### Do the timers last?

The same search on two more days, one six months later and one almost seven years later:

![Spectra of three trading days](results/spectra_3_days.png)

Here brightness is the share of the day's orders in each spike, on the same scale for all three days. The ten largest spikes of January 2019, as extra orders in % of all orders of the day:

| Peak near | 2019-01-30 | 2019-07-30 | 2025-12-09 |
|---|---|---|---|
| 30 ms | 1.69% | 1.72% | not in the top 20 |
| 20 s | 1.28% | 1.74% | 0.03% |
| 50 ms | 0.61% | 0.27% | 0.51% |
| 500 ms | 0.46% | 0.95% | 0.06% |
| 100 ms | 0.43% | 0.20% | 0.65% |
| 1 s | 0.38% | 0.35% | 0.34% |
| 300 ms | 0.28% | 0.12% | not in the top 20 |
| 25 ms | 0.25% | not in the top 20 | not in the top 20 |
| 5 s | 0.20% | 0.19% | 0.11% |
| 2 s | 0.17% | 0.22% | 0.03% |

- **Most of the times stayed.** The rule was fixed before looking: a spike counts as kept if it is among the 20 largest of the other day, within 0.3 ms. Eight of the ten were kept in July 2019 and seven in December 2025. In July the 500 ms spike peaked at 500.5 ms, just outside the rule.
- **The two largest faded.** In 2019 the spikes at 30 ms and 20 s each held more than 1% of all orders. In December 2025 the one at 20 s held 0.03%, and the one at 30 ms was no longer among the 20 largest.
- **The odd ones moved a little, then left the list.** The spikes near 2.503 s and 6.025 s in January were near 2.502 s and 6.024 s in July, next to a new one near 5.024 s. None of them is among the 20 largest of December 2025.
- **Fewer round times:** 74% and 72% of the spikes peaked at a whole millisecond in 2019, and 58% in December 2025.

Three days can show that the pattern changed, but not when or why. Not every spike is spread evenly either: three funds hold 63% of the one near 10.4 ms in July.

## Related work

- **Hasbrouck and Saar (2009)** studied 100 Nasdaq stocks on INET and found that over one third of nonmarketable limit orders were cancelled within two seconds. They called them "fleeting orders". Their sample and order types differ from the ones here, so the percentages are not directly comparable. [Journal of Financial Markets 12(2), 143-172](https://econpapers.repec.org/RePEc:eee:finmar:v:12:y:2009:i:2:p:143-172)
- **Prix, Loistl and Huetl (2007)** found peaks in the lifetimes of cancelled Xetra orders at 1, 2, 30 and 60 seconds, among others. Lifetimes at round times are therefore a known pattern. The search above finds it in one day of Nasdaq data with nanosecond timestamps, including times below one second. [European Journal of Finance 13(8), 717-739](https://doi.org/10.1080/13518470701705538)
- **Cheung, Feng, Srinivas and Ramakrishnan (2026)** predict when a passive order fills and whether the fill is adverse, using simulated orders that are never cancelled. The next question here is about real orders that were cancelled: what did cancelling save them? [arXiv:2612.12087](https://arxiv.org/abs/2612.12087)

## Quick start

No download needed. This writes a small synthetic file, follows its orders and prints the same tables as above:

~~~
cmake -B build
cmake --build build
python3 tools/make_sample.py sample.itch
./build/itch_lifetimes sample.itch
~~~

The sample has the right format, but its orders are random and say nothing about a real market.

**Requirements:** CMake 3.25 or later, a C++20 compiler (GCC and Clang are tested on every push) and Linux or macOS. The tests and scripts use Python 3.9 or later; only the plot needs matplotlib 3.5 or later.

## Build

~~~
cmake -B build
cmake --build build
ctest --test-dir build
~~~

The tests download GoogleTest. To build without them, add `-DBUILD_TESTING=OFF` to the first command.

## Data

Market data is not included in this repository. Download the sample file `01302019.NASDAQ_ITCH50.gz` (4.8 GB) from NASDAQ's public ITCH samples at https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/ and place it in `data/`.

## Run

~~~
gunzip -k data/01302019.NASDAQ_ITCH50.gz
./build/itch_count < data/01302019.NASDAQ_ITCH50
./build/itch_count_mmap data/01302019.NASDAQ_ITCH50
./build/itch_count_chunked data/01302019.NASDAQ_ITCH50
./build/itch_show_adds data/01302019.NASDAQ_ITCH50 AAPL
./build/itch_lifetimes data/01302019.NASDAQ_ITCH50 results/lifetimes_2019-01-30.csv
./build/itch_spikes data/01302019.NASDAQ_ITCH50 > results/spikes_2019-01-30.txt
./build/itch_book data/01302019.NASDAQ_ITCH50 AAPL
./build/itch_fills data/01302019.NASDAQ_ITCH50
./build/itch_withdraw data/01302019.NASDAQ_ITCH50
python3 plots/plot_spectrum.py results/spikes_2019-01-30.txt results/lifetimes_2019-01-30.csv results/spectrum_2019-01-30.png  # needs matplotlib
python3 plots/plot_spectra.py results/spectra_3_days.png "January 2019=results/spikes_2019-01-30.txt" "July 2019=results/spikes_2019-07-30.txt" "December 2025=results/spikes_2025-12-09.txt"
python3 plots/plot_reaction.py results/reaction_time.png "January 2019=results/withdraw_2019-01-30.txt" "July 2019=results/withdraw_2019-07-30.txt" "December 2025=results/withdraw_2025-12-09.txt"
python3 plots/plot_lifetimes.py results/lifetimes_2019-01-30.csv results/lifetimes_2019-01-30.png  # needs matplotlib
python3 bench/run_bench.py data/01302019.NASDAQ_ITCH50
ctest --test-dir build
~~~

## Roadmap

- [x] Benchmark harness: N runs per configuration, mean with 95% confidence interval, randomized run order
- [x] Decoders for all order messages (A, F, E, C, X, D, U)
- [x] Order lifetime tracker
- [x] Search for lifetimes that are too common to be chance
- [ ] Full order book
- [x] Unit tests (GoogleTest), and a test that runs every reader on valid and damaged files
- [x] Continuous integration: Linux and macOS, GCC and Clang, address and undefined-behavior sanitizers
- [ ] Deterministic replay with SHA-256 state hashes
- [ ] Per-event latency (p50 / p99 / p99.9) on a dedicated Linux machine
