# Prediction for June 12, 2026

Written before running `itch_withdraw` on that day. The rules were chosen on January 30, 2019 and also seen on July 30, 2019 and December 9, 2025. Nothing below will be edited after the run; the outcome goes in a separate section.

1. An order that stays the whole minute loses money after a fill, and between 66% and 73% of its fills are regretted.
2. Leaving when 50% of the shares in front are withdrawn does worse than staying.
3. Leaving within 10 microseconds, once 25% of the shares in front are executed within 0.1 s, does better than staying.
4. The same rule 300 microseconds after the warning keeps less than half of what it saves at 1 microsecond.
5. Every rule in the table still loses money on average.

For 2 and 3, "worse" and "better" mean that the 95% interval of `saved` does not contain zero.

## Outcome

Run on December 27, 2026, after the predictions above were pushed (commit 4ea547a). Full table: `withdraw_2026-06-12.txt`.

| | Result | Held |
|---|---|---|
| 1 | Loses 0.341 ± 0.008 cents per share, but only 65.3% of the fills are regretted, below the range | No |
| 2 | 0.067 ± 0.007 cents worse | Yes |
| 3 | 0.043 ± 0.003 cents better | Yes |
| 4 | 0.012 of 0.046 cents is left, 26% | Yes |
| 5 | The best rule, a timer of 0.1 s, loses 0.220 ± 0.069 cents and fills 0.5% of the orders | Yes |

This was the first day of trading of SpaceX, with more than twice the orders of December 9, 2025. That was not known when the predictions were written.
