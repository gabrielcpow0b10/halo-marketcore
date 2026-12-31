# Prediction: do machines react more than they used to?

Written before running `itch_reactions` on any real day. The fixed waiting times found by `itch_spikes` almost disappeared between 2019 and 2026. The guess: programs now watch the market more and wait for clocks less.

The days are January 30, 2019, July 30, 2019, December 9, 2025 and June 12, 2026. "Extra" is the number in the row `10 us to 1 ms` of the `trades` table: orders withdrawn just after a trade in their stock, minus those withdrawn just before one, in % of all withdrawals counted.

1. Extra is above zero on all four days.
2. Extra is larger on each of the two later days than on each of the two days of 2019.
3. Extra is larger in June 2026 than in December 2025.
4. The part of extra that comes within 100 microseconds is larger in June 2026 than in January 2019.

For 1, the 95% interval must not contain zero. For 2 and 3, the two intervals must not overlap. Nothing above will be edited after the run; the outcome goes in a separate section.

## Outcome

Run on December 28, 2026, after the predictions above were pushed (commit e78b5f1). Full tables: `reactions_*.txt`.

| | Result | Held |
|---|---|---|
| 1 | 4.93 ± 0.21, 5.73 ± 0.19, 9.35 ± 0.56 and 6.43 ± 0.39 % | Yes |
| 2 | Yes, but June 2026 clears July 2019 by little: 6.04 against 5.92 at the edges of the intervals | Yes |
| 3 | Smaller in June 2026 than in December 2025 | No |
| 4 | Smaller: 1.97 ± 0.14 against 2.26 ± 0.10 % between 10 and 100 microseconds, and next to nothing below 10 on both days | No |

The lines `extra for every 100 of them`, `the same without` and `each nanosecond counted once` were added to the program after these results were seen, so they test nothing that was predicted.
