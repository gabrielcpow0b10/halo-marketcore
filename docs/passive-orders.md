# The order book, and what happens after a passive order fills

[Back to the README](../README.md)

## Is the order book right?

`itch_book` rebuilds the book of every stock and checks each execution of the regular session against price-time priority. On 2019-01-30:

| Check | Result |
|---|---|
| Executions at the best price in the book | 7,998,757 of 7,998,757 |
| Executions of the first order in line | 7,991,725 (99.91%) |
| Events that left a stock's book locked or crossed | 655 of 350,857,848 |
| Bad references, or orders left at the end | 0 |

The other 7,032 executions, at the best price but not of the first order in line, have no explanation here yet. Executions at a price different from the order's own (type C) are not checked.

## What happens after a fill?

`itch_fills` and `itch_withdraw` place imaginary orders at the back of the real queue, one to buy and one to sell, in stocks whose spread is one cent. Each waits up to one minute. If it fills, the price paid is compared with the middle price 10 seconds later.

| Day | Orders | Filled | Followed by a worse price | After the fill, cents per share |
|---|---|---|---|---|
| 2019-01-30 | 866,540 | 29.6% | 69.5% | -0.512 ± 0.011 |
| 2019-07-30 | 1,070,340 | 26.0% | 69.9% | -0.506 ± 0.010 |
| 2025-12-09 | 1,386,618 | 23.3% | 69.1% | -0.412 ± 0.007 |
| 2026-06-12 | 1,269,878 | 28.6% | 65.3% | -0.341 ± 0.008 |

This is adverse selection: an order to buy fills most easily when the price is about to fall. A fill is counted only when somebody behind the order was served, which misses some. Counting every doubtful case as a fill moves the 69 to 70% of the first three days to about 68%.

## What is reacting faster worth?

Can an order see it coming and leave? The warning tested here: 25% of the shares in front were executed within 0.1 s. The rule is the same everywhere and only the time to get out changes. Cents saved per share, against staying:

| Time to get out | 2019-01-30 | 2019-07-30 | 2025-12-09 | 2026-06-12 |
|---|---|---|---|---|
| 1 µs | 0.071 ± 0.006 | 0.076 ± 0.006 | 0.035 ± 0.004 | 0.046 ± 0.003 |
| 10 µs | 0.068 ± 0.006 | 0.073 ± 0.006 | 0.031 ± 0.004 | 0.043 ± 0.003 |
| 30 µs | 0.058 ± 0.005 | 0.057 ± 0.005 | 0.024 ± 0.003 | 0.031 ± 0.003 |
| 100 µs | 0.031 ± 0.004 | 0.030 ± 0.005 | 0.018 ± 0.003 | 0.018 ± 0.002 |
| 300 µs | 0.018 ± 0.004 | 0.023 ± 0.004 | 0.010 ± 0.003 | 0.012 ± 0.002 |
| 1 ms | 0.000 ± 0.003 | 0.007 ± 0.003 | -0.001 ± 0.002 | 0.003 ± 0.001 |

![Cents saved against the time to get out of the line](../results/reaction_time.png)

- **The warning is worth something only to a fast reader.** At 300 µs about a quarter of the benefit is left, and at 1 ms almost none.
- **It makes the loss smaller, not positive.** Every rule tested still loses money on average, before any fee or rebate.
- **The first idea failed.** Leaving when the orders in front are withdrawn does worse than staying, on all four days.

The rule was chosen on 2019-01-30. For the last day, [five predictions](../results/prediction_2026-06-12.md) were committed before the run: four held and one missed by 0.7 points.

**Limits:** the imaginary orders are assumed to be small and to change nobody's behavior. Only spreads of one cent are covered, and 10 seconds is a choice. Fees and rebates are not included. The time to get out is counted from the exchange's timestamp, so in practice it has to include the network in both directions. Intervals treat each stock as one unit and describe one day; days differ by more. The results do not show that anybody had better information: a price can also move because the queue ran out.
