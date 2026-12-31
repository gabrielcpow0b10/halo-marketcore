# halo-marketcore

[![CI](https://github.com/gabrielcpow0b10/halo-marketcore/actions/workflows/ci.yml/badge.svg)](https://github.com/gabrielcpow0b10/halo-marketcore/actions/workflows/ci.yml)

**A C++20 engine that rebuilds the Nasdaq order book from raw exchange data, and measures what a passive order gains by reacting faster.**

It reads every order message of a trading day (Nasdaq TotalView-ITCH 5.0), puts the book of every stock back together, and places simulated orders in the real queue to see what happens to them.

![Cents saved against the time to get out of the line, on four trading days](results/reaction_time.png)

*An order waiting in line sees a warning: a quarter of the shares in front of it just traded. How much does it save by leaving? It depends on how fast it leaves. At 10 µs the warning is worth something on all four days. At 1 ms almost nothing is left. The bands are 95% intervals.*

## What it found

| Question | Answer | Details |
|---|---|---|
| **Is the rebuilt book right?** | All 47.0 million executions checked on four days took place at the best price in the book, and 99.88% were of the first order in line | [Order book](docs/passive-orders.md#is-the-order-book-right) |
| **What happens after a passive order fills?** | Ten seconds after the fill, the price has moved against the order in 65 to 70% of the cases (4.6 million simulated orders, four days) | [Fills](docs/passive-orders.md#what-happens-after-a-fill) |
| **What is reacting faster worth?** | At 300 µs, 25 to 30% of the benefit at 1 µs is left. Reacting faster makes the loss smaller, but no rule tested makes money | [Reaction time](docs/passive-orders.md#what-is-reacting-faster-worth) |
| **How long do orders live?** | On the four days, 43 to 63% are withdrawn within one second, and many at round times such as 100 ms or 1 s, as if a timer did it | [Lifetimes](docs/order-lifetimes.md) |
| **Do orders leave because of a trade?** | More than they used to: for every 100 trades, about 63 extra orders were withdrawn within a millisecond in 2019, and about 90 in December 2025 | [Reactions](docs/reactions.md) |
| **How fast can a day be read?** | 368 million messages in 3.31 ± 0.01 s from the disk of a Mac mini, 4 times faster than one read per message. The best reader changes with the machine | [Reading speed](docs/reading-speed.md) |

## How the results are kept honest

- **Predictions come first.** Nine were committed before the run that tested them, [five](results/prediction_2026-06-12.md) and [four](results/prediction_reactions.md). Six held and three missed, and the misses are published too.
- **Rules are chosen on one day and tested on others,** from 2019 to 2026.
- **Every measured gain or time carries a 95% interval.**
- **Ideas that failed stay in.** Leaving the queue when the orders in front are withdrawn looked sensible, and does worse than staying on all four days.
- **Every table is computed twice.** A second engine in Python, slow and with no shared code, must give the same numbers on random days. Another test compares the tables in these documents with the saved results.
- **Two machines, the same answers.** An Apple M4 with Clang and a Ryzen with GCC write the same tables for January 30, 2019, byte for byte.
- **A damaged or incomplete day stops the program.** Every order must be followed to its end before any result about orders is written.

## How it works

~~~mermaid
flowchart LR
    A[ITCH 5.0 file] --> B[Message reader]
    B --> C[Order decoders]
    C --> D[Lifetime tracker]
    C --> E[Order book<br/>every stock]
    E --> F[Simulated orders<br/>in the real queue]
    E --> I[Withdrawals<br/>around each trade]
    D --> G[Hidden timers]
    F --> H[Fills, regret and<br/>value of reaction time]
~~~

| Folder | What is inside |
|---|---|
| `include/itch/` | The engine: message reader, decoders, order book, lifetime tracker, simulated orders |
| `src/` | One small program per question |
| `tests/` | Unit tests, the second engine that computes every table again, a check of the numbers in the documents, and runs on damaged files |
| `tools/` | A generator of synthetic files, and a script that writes every table again |
| `results/`, `plots/`, `bench/` | Every table and figure, with the scripts that make them |

## Quick start

No market data needed. This writes a small synthetic file, follows its orders and prints the same tables as on a real day:

~~~
cmake -B build
cmake --build build
python3 tools/make_sample.py sample.itch
./build/itch_lifetimes sample.itch
~~~

The sample has the right format, but its orders are random and say nothing about a real market. To run the tests, use `ctest --test-dir build`. To repeat the results with real data, see [Running it](docs/running.md).

**Requirements:** CMake 3.25 or later, a C++20 compiler and Linux or macOS. GCC and Clang are tested on every push, with address and undefined-behavior sanitizers. The tests and scripts use Python 3.9 or later; only the plots need matplotlib 3.5 or later.

## What it does not show

- The simulated orders are assumed to be small and to change nobody's behavior.
- Fees and rebates are not included yet, and only spreads of one cent are covered.
- Four days are four days. One of them, June 12, 2026, was the [first day of trading of SpaceX](https://www.npr.org/2026/06/12/nx-s1-5855004/stock-ai-spacex-ipo-elon-musk).
- Only the book of Nasdaq is seen. The same stocks trade on other exchanges at the same time.
- The data does not say who sent an order or why.

This is a research project, not investment advice. No real order is sent.

## Next

- [ ] Fees and rebates, and a combined model tested on days that did not choose it
- [ ] Live test with paper money and a public scoreboard
- [ ] Deterministic replay with SHA-256 state hashes
- [ ] Per-event latency (p50 / p99 / p99.9) on a dedicated Linux machine

## Related work

- **Hasbrouck and Saar (2009)** studied 100 Nasdaq stocks on INET and found that over one third of nonmarketable limit orders were cancelled within two seconds. They called them "fleeting orders". Their sample and order types differ from the ones here, so the percentages are not directly comparable. [Journal of Financial Markets 12(2), 143-172](https://econpapers.repec.org/RePEc:eee:finmar:v:12:y:2009:i:2:p:143-172)
- **Prix, Loistl and Huetl (2007)** found peaks in the lifetimes of cancelled Xetra orders at 1, 2, 30 and 60 seconds, among others. Lifetimes at round times are therefore a known pattern. The search here finds it in one day of Nasdaq data with nanosecond timestamps, including times below one second. [European Journal of Finance 13(8), 717-739](https://doi.org/10.1080/13518470701705538)
- **Cheung, Feng, Srinivas and Ramakrishnan (2026)** train models on Nasdaq data to predict when a passive order fills and whether the fill is adverse. Their backtest also cancels a waiting order when the model expects a bad fill, and delays new orders to study latency. Here there is no model, only one fixed warning, and the question is what the time to leave the queue is worth. [arXiv:2612.12087](https://arxiv.org/abs/2612.12087)

## License

MIT. Market data belongs to Nasdaq and is not included.
