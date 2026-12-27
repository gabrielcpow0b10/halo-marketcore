# halo-marketcore

[![CI](https://github.com/gabrielcpow0b10/halo-marketcore/actions/workflows/ci.yml/badge.svg)](https://github.com/gabrielcpow0b10/halo-marketcore/actions/workflows/ci.yml)

A C++20 engine for NASDAQ TotalView-ITCH 5.0 market data, built around two ideas:

- **Every performance number carries error bars.** Claims come from repeated, controlled runs, not single measurements.
- **Every run is reproducible.** The goal is deterministic replay, where the same input always produces the same state.

**Status:** in active development. The engine decodes every order message of a full trading day, rebuilds the order book of every stock, and places simulated orders in the real queue. Four days are measured so far, from 2019 to 2026. Next: trading costs, per-event latency and a live test with paper money.

| Question | Short answer |
|---|---|
| [How fast can a full day be read?](#first-experiment-how-fast-can-we-read-a-full-trading-day) | 368 million messages in 3.26 ± 0.01 s, 4.1 times faster than one read per message |
| [How long do orders live?](#second-experiment-how-long-do-orders-live) | Many end at round times such as 100 ms and 1 s, as if a timer had withdrawn them |
| [Is the rebuilt book right?](#third-experiment-is-the-order-book-right) | All 7,998,757 executions checked on one day took place at the best price in the book |
| [What happens after a passive order fills?](#fourth-experiment-what-happens-after-a-passive-order-fills) | 65 to 70% of the fills are followed by a worse price 10 s later |
| [What is reacting faster worth?](#what-is-reacting-faster-worth) | Leaving within 10 µs of a warning helps on all four days; after 1 ms almost nothing is left |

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

**Limits:** these numbers are for one trading day; three more days are compared below. All stocks and all hours are pooled. An order that was partly executed and then deleted counts as withdrawn. The data does not say who sent an order or why.

### Do the timers last?

The same search on three more days, six months, almost seven years and more than seven years later. The picture shows the first three:

![Spectra of three trading days](results/spectra_3_days.png)

Here brightness is the share of the day's orders in each spike, on the same scale for all three days. The ten largest spikes of January 2019, as extra orders in % of all orders of the day:

| Peak near | 2019-01-30 | 2019-07-30 | 2025-12-09 | 2026-06-12 |
|---|---|---|---|---|
| 30 ms | 1.69% | 1.72% | not in the top 20 | not in the top 20 |
| 20 s | 1.28% | 1.74% | 0.03% | 0.02% |
| 50 ms | 0.61% | 0.27% | 0.51% | 0.47% |
| 500 ms | 0.46% | 0.95% | 0.06% | 0.02% |
| 100 ms | 0.43% | 0.20% | 0.65% | 0.35% |
| 1 s | 0.38% | 0.35% | 0.34% | 0.16% |
| 300 ms | 0.28% | 0.12% | not in the top 20 | not in the top 20 |
| 25 ms | 0.25% | not in the top 20 | not in the top 20 | not in the top 20 |
| 5 s | 0.20% | 0.19% | 0.11% | 0.08% |
| 2 s | 0.17% | 0.22% | 0.03% | 0.04% |
| **All 20 largest** | **6.6%** | **7.5%** | **3.4%** | **1.9%** |

- **Most of the times stayed.** The rule was fixed before looking: a spike counts as kept if it is among the 20 largest of the other day, within 0.3 ms. Eight of the ten were kept in July 2019, seven in December 2025 and the same seven in June 2026. In July the 500 ms spike peaked at 500.5 ms, just outside the rule.
- **The two largest faded.** In 2019 the spikes at 30 ms and 20 s each held more than 1% of all orders. On the two later days the one at 20 s held 0.03% or less, and the one at 30 ms was no longer among the 20 largest.
- **The odd ones moved a little, then left the list.** The spikes near 2.503 s and 6.025 s in January were near 2.502 s and 6.024 s in July, next to a new one near 5.024 s. None of them is among the 20 largest of the two later days.
- **Timers hold a smaller share of the orders.** The 20 largest spikes together held 6.6% and 7.5% of all orders on the two days of 2019, and 3.4% and 1.9% on the later two.

June 12, 2026 was not an ordinary day: it was the [first day of trading of SpaceX](https://www.npr.org/2026/06/12/nx-s1-5855004/stock-ai-spacex-ipo-elon-musk), with 456 million orders against 216 million in December 2025. Four days can show that the pattern changed, but not when or why. Not every spike is spread evenly either: three funds hold 63% of the one near 10.4 ms in July.

## Third experiment: is the order book right?

`itch_book` rebuilds the book of every stock and checks each execution of the regular session against price-time priority. On 2019-01-30:

| Check | Result |
|---|---|
| Executions at the best price in the book | 7,998,757 of 7,998,757 |
| Executions of the first order in line | 7,991,725 (99.91%) |
| Events that left a stock's book locked or crossed | 655 of 350,857,848 |
| Bad references, or orders left at the end | 0 |

The other 7,032 executions, at the best price but not of the first order in line, have no explanation here yet. Executions at a price different from the order's own (type C) are not checked.

## Fourth experiment: what happens after a passive order fills?

`itch_fills` and `itch_withdraw` place imaginary orders at the back of the real queue, one to buy and one to sell, in stocks whose spread is one cent. Each waits up to one minute. If it fills, the price paid is compared with the middle price 10 seconds later.

| Day | Orders | Filled | Followed by a worse price | After the fill, cents per share |
|---|---|---|---|---|
| 2019-01-30 | 866,540 | 29.6% | 69.5% | -0.512 ± 0.011 |
| 2019-07-30 | 1,070,340 | 26.0% | 69.9% | -0.506 ± 0.010 |
| 2025-12-09 | 1,386,618 | 23.3% | 69.1% | -0.412 ± 0.007 |
| 2026-06-12 | 1,269,878 | 28.6% | 65.3% | -0.341 ± 0.008 |

This is adverse selection: an order to buy fills most easily when the price is about to fall. A fill is counted only when somebody behind the order was served, which misses some. Counting every doubtful case as a fill moves the 69 to 70% of the first three days to about 68%.

### What is reacting faster worth?

Can an order see it coming and leave? The warning tested here: 25% of the shares in front were executed within 0.1 s. The rule is the same everywhere and only the time to get out changes. Cents saved per share, against staying:

| Time to get out | 2019-01-30 | 2019-07-30 | 2025-12-09 | 2026-06-12 |
|---|---|---|---|---|
| 1 µs | 0.071 ± 0.006 | 0.076 ± 0.006 | 0.035 ± 0.004 | 0.046 ± 0.003 |
| 10 µs | 0.068 ± 0.006 | 0.073 ± 0.006 | 0.031 ± 0.004 | 0.043 ± 0.003 |
| 30 µs | 0.058 ± 0.005 | 0.057 ± 0.005 | 0.024 ± 0.003 | 0.031 ± 0.003 |
| 100 µs | 0.031 ± 0.004 | 0.030 ± 0.005 | 0.018 ± 0.003 | 0.018 ± 0.002 |
| 300 µs | 0.018 ± 0.004 | 0.023 ± 0.004 | 0.010 ± 0.003 | 0.012 ± 0.002 |
| 1 ms | 0.000 ± 0.003 | 0.007 ± 0.003 | -0.001 ± 0.002 | 0.003 ± 0.001 |

![Cents saved against the time to get out of the line](results/reaction_time.png)

- **The warning is worth something only to a fast reader.** At 300 µs about a quarter of the benefit is left, and at 1 ms almost none.
- **It makes the loss smaller, not positive.** Every rule tested still loses money on average, before any fee or rebate.
- **The first idea failed.** Leaving when the orders in front are withdrawn does worse than staying, on all four days.

The rule was chosen on 2019-01-30. For the last day, [five predictions](results/prediction_2026-06-12.md) were committed before the run: four held and one missed by 0.7 points.

**Limits:** the imaginary orders are assumed to be small and to change nobody's behavior. Only spreads of one cent are covered, and 10 seconds is a choice. Fees and rebates are not included. The time to get out is counted from the exchange's timestamp, so in practice it has to include the network in both directions. Intervals treat each stock as one unit and describe one day; days differ by more. The results do not show that anybody had better information: a price can also move because the queue ran out.

## Related work

- **Hasbrouck and Saar (2009)** studied 100 Nasdaq stocks on INET and found that over one third of nonmarketable limit orders were cancelled within two seconds. They called them "fleeting orders". Their sample and order types differ from the ones here, so the percentages are not directly comparable. [Journal of Financial Markets 12(2), 143-172](https://econpapers.repec.org/RePEc:eee:finmar:v:12:y:2009:i:2:p:143-172)
- **Prix, Loistl and Huetl (2007)** found peaks in the lifetimes of cancelled Xetra orders at 1, 2, 30 and 60 seconds, among others. Lifetimes at round times are therefore a known pattern. The search above finds it in one day of Nasdaq data with nanosecond timestamps, including times below one second. [European Journal of Finance 13(8), 717-739](https://doi.org/10.1080/13518470701705538)
- **Cheung, Feng, Srinivas and Ramakrishnan (2026)** predict when a passive order fills and whether the fill is adverse, using simulated orders that are never cancelled. The simulated orders here can leave the queue, and the question is what leaving earlier saves. [arXiv:2612.12087](https://arxiv.org/abs/2612.12087)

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
./build/itch_withdraw data/01302019.NASDAQ_ITCH50 > results/withdraw_2019-01-30.txt
python3 plots/plot_spectrum.py results/spikes_2019-01-30.txt results/lifetimes_2019-01-30.csv results/spectrum_2019-01-30.png  # needs matplotlib
python3 plots/plot_spectra.py results/spectra_3_days.png "January 2019=results/spikes_2019-01-30.txt" "July 2019=results/spikes_2019-07-30.txt" "December 2025=results/spikes_2025-12-09.txt"
python3 plots/plot_reaction.py results/reaction_time.png "January 2019=results/withdraw_2019-01-30.txt" "July 2019=results/withdraw_2019-07-30.txt" "December 2025=results/withdraw_2025-12-09.txt" "June 2026=results/withdraw_2026-06-12.txt"
python3 plots/plot_lifetimes.py results/lifetimes_2019-01-30.csv results/lifetimes_2019-01-30.png  # needs matplotlib
python3 bench/run_bench.py data/01302019.NASDAQ_ITCH50
ctest --test-dir build
~~~

## Roadmap

- [x] Benchmark harness: N runs per configuration, mean with 95% confidence interval, randomized run order
- [x] Decoders for all order messages (A, F, E, C, X, D, U)
- [x] Order lifetime tracker
- [x] Search for lifetimes that are too common to be chance
- [x] Full order book, checked against every execution
- [x] Simulated passive orders, and rules for leaving the queue
- [ ] Fees and rebates, and a combined model tested on days that did not choose it
- [ ] Live test with paper money and a public scoreboard
- [x] Unit tests (GoogleTest), and a test that runs every reader on valid and damaged files
- [x] Continuous integration: Linux and macOS, GCC and Clang, address and undefined-behavior sanitizers
- [ ] Deterministic replay with SHA-256 state hashes
- [ ] Per-event latency (p50 / p99 / p99.9) on a dedicated Linux machine
