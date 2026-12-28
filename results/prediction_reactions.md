# Prediction: do machines react more than they used to?

Written before running `itch_reactions` on any real day. The fixed waiting times found by `itch_spikes` almost disappeared between 2019 and 2026. The guess: programs now watch the market more and wait for clocks less.

The days are January 30, 2019, July 30, 2019, December 9, 2025 and June 12, 2026. "Extra" is the number in the row `10 us to 1 ms` of the `trades` table: orders withdrawn just after a trade in their stock, minus those withdrawn just before one, in % of all withdrawals counted.

1. Extra is above zero on all four days.
2. Extra is larger on each of the two later days than on each of the two days of 2019.
3. Extra is larger in June 2026 than in December 2025.
4. The part of extra that comes within 100 microseconds is larger in June 2026 than in January 2019.

For 1, the 95% interval must not contain zero. For 2 and 3, the two intervals must not overlap. Nothing above will be edited after the run; the outcome goes in a separate section.
