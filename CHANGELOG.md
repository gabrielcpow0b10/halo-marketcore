# Changelog

## 0.2.0 (2026-12-31)

The order book, simulated orders in the real queue, and four days instead of one.

- Shorter README; the experiments moved to `docs/`.
- `itch_spikes` searches for lifetimes that are far more common than their neighbours, and counts the stocks behind each one.
- Spikes of 2019-07-30, 2025-12-09 and 2026-06-12, compared with 2019-01-30.
- `itch_book` rebuilds the order book of every stock and checks every execution against price-time priority.
- `itch_fills` places imaginary orders in the real line and measures how often they fill, and what the price does next.
- The rules for leaving the line, tested on 2026-06-12 against predictions committed before the run.
- `itch_withdraw` compares rules for leaving the line: a plain timer against watching the orders in front leave or be bought.
- `itch_reactions` measures how many orders are withdrawn right after a trade or a change of the best price, against right before it.
- `run_bench.py --cold` empties the file cache before every run, and the readers were timed on a second machine.
- Every table of the analysis programs is computed again by a second engine in Python, on random days.
- A test compares the tables in the documents with the saved results.
- `itch_book` checks a stock only while it is open for trading. The counts of stopped stocks are printed apart.
- `itch_reactions` also counts the trades of one nanosecond once.
- The analysis programs read the file in chunks of 8 MiB, the fastest reader of the benchmark on the Mac mini.
- Tables of the four days from every analysis program. `tools/all_results.sh` writes them all again.
- Fixed: `itch_show_adds` reported success on an incomplete file.
- Fixed: the second table of `itch_reactions` counted a withdrawal that moves the price after the last change but not before the next one. Such a withdrawal is now left out, and the values between 10 us and 1 ms move by less than half a point. The table of trades is not affected.
- Fixed: a file cut exactly between two messages, or one where time goes back, was accepted as a whole day.
- Fixed: `itch_fills` divided by zero when both sides of the book held orders for no shares. Such orders are now rejected.

## 0.1.0 (2026-12-25)

First tagged version.

- Three readers for ITCH 5.0 files (`fread`, `mmap`, 8 MiB `read()` chunks) and a randomized benchmark with 95% confidence intervals.
- Decoders for the seven order messages: A, F, E, C, X, D and U.
- An order lifetime tracker, and the lifetimes of every order on 2019-01-30.
- Every program reports damaged or incomplete input and exits with an error.
- A synthetic sample generator, tests, and CI on Linux and macOS.

Not included yet: the order book.
