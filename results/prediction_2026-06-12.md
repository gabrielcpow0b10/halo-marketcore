# Prediction for June 12, 2026

Written before running `itch_withdraw` on that day. The rules were chosen on January 30, 2019 and also seen on July 30, 2019 and December 9, 2025. Nothing below will be edited after the run; the outcome goes in a separate section.

1. An order that stays the whole minute loses money after a fill, and between 66% and 73% of its fills are regretted.
2. Leaving when 50% of the shares in front are withdrawn does worse than staying.
3. Leaving within 10 microseconds, once 25% of the shares in front are executed within 0.1 s, does better than staying.
4. The same rule 300 microseconds after the warning keeps less than half of what it saves at 1 microsecond.
5. Every rule in the table still loses money on average.

For 2 and 3, "worse" and "better" mean that the 95% interval of `saved` does not contain zero.
