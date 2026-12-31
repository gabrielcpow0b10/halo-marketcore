# Do orders leave because of a trade?

[Back to the README](../README.md)

The [fixed waiting times](order-lifetimes.md#do-the-timers-last) that were common in 2019 hold a smaller share of the orders in 2025 and 2026. One guess: programs now watch the market more and wait for clocks less. `itch_reactions` tests the first half of it.

## How it is measured

Orders are withdrawn for many reasons, and more of them when the market is busy. So the count of withdrawals just **after** a trade says little by itself. It is compared with the count just **before** a trade of the same stock. A busy market raises both; a reaction can only come after. The difference is called extra.

- Withdrawals and replacements count. Executed orders and partial cancellations do not.
- Only orders that had waited more than 0.1 s count. A younger one could arrive after a trade and leave at once, which would look like a reaction. On 2019-01-30 this leaves out about a third of all orders.
- In a simulated market where nobody reacts, extra is zero within its interval.

## What it shows

Extra between 10 microseconds and 1 millisecond from a trade, 9:35 to 15:55, all stocks:

| Day | Trades | Extra, % of the withdrawals | Extra for every 100 trades | Without the stock with the most trades | Trades of one nanosecond counted once |
|---|---|---|---|---|---|
| 2019-01-30 | 8.7 million | 4.93 ± 0.21 | 63.2 ± 1.8 | 63.4 ± 1.8 (SPY) | 95.7 ± 3.2 |
| 2019-07-30 | 8.2 million | 5.73 ± 0.19 | 62.2 ± 1.8 | 62.5 ± 1.8 (BYND) | 90.8 ± 3.0 |
| 2025-12-09 | 16.9 million | 9.35 ± 0.56 | 90.1 ± 3.0 | 89.9 ± 3.0 (NVDA) | 149.0 ± 5.4 |
| 2026-06-12 | 25.0 million | 6.43 ± 0.39 | 85.9 ± 19.9 | 97.3 ± 2.9 (SPCX) | 134.6 ± 29.4 |

- **More orders leave right after a trade on the two later days.** This was [predicted before the run](../results/prediction_reactions.md). Two of the four predictions there failed.
- **It is not only that there are more trades.** For every 100 trades, about 62 to 63 extra orders left in 2019, and about 90 in December 2025. One large order can make several trades in the same nanosecond; when those count once, the numbers are 96 and 91 in 2019, and 149 in December 2025. These counts were added after seeing the first results.
- **The growth is not in the fastest reactions.** Between 10 and 100 microseconds extra stayed between 2.0 and 2.8%. Between 100 microseconds and 1 millisecond it went from 2.7 and 2.9% to 6.9 and 4.5%. Between 1 and 10 milliseconds it fell from 2.2 and 2.0% to 0.7 and 0.8%.
- **SpaceX hides part of it in June 2026.** On its first day of trading it had 11.9% of all trades, and about 1 extra order for every 100 of them. Without it the interval shrinks from 19.9 to 2.9.

## Limits

- The low number of SpaceX does not mean that nobody reacted. It had about 3 million trades in one session. When trades come that close together, almost every withdrawal is just after one trade and just before another, and this method cannot tell them apart.
- A withdrawal after a trade may answer to something else that caused both, such as news or a move in another market.
- The intervals treat each stock as one unit. A shock that moves many stocks at once would make them too narrow.
- Four days can show that something changed, but not when or why. The data does not say who sent an order.
