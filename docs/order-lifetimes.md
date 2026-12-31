# How long do orders live?

[Back to the README](../README.md)

Every order of January 30, 2019 is followed from birth to death (`itch_lifetimes`). The books balance exactly:

| | Orders |
|---|---|
| Born (A + F + U) | 191,919,099 |
| Deleted | 158,273,361 |
| Replaced | 27,222,746 |
| Fully executed | 6,422,992 |
| Unaccounted for | 0 |

![Histogram and running total of order lifetimes](../results/lifetimes_2019-01-30.png)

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

The four days side by side, as a share of all orders of the day:

| Withdrawn in less than | 2019-01-30 | 2019-07-30 | 2025-12-09 | 2026-06-12 |
|---|---|---|---|---|
| 100 µs | 7.33% | 6.69% | 5.69% | 6.53% |
| 1 ms | 12.71% | 11.38% | 13.47% | 14.32% |
| 100 ms | 31.78% | 27.01% | 35.50% | 42.27% |
| 1 s | 49.82% | 42.66% | 54.89% | 63.23% |
| 1 min | 88.43% | 85.85% | 84.31% | 89.11% |
| **Fully executed, at any time** | **3.9%** | **4.4%** | **5.1%** | **3.7%** |
| Orders | 164,696,353 | 125,460,750 | 215,907,776 | 455,521,034 |

## Hidden timers

The histogram has narrow spikes. To avoid picking them by eye, `itch_spikes` searches every 0.1 ms bin from 5 ms to 30 s for lifetimes that are far more common than their neighbours. It is not told where to look.

![Order lifetimes drawn as an emission spectrum](../results/spectrum_2019-01-30.png)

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

- **These look like timers:** programs that withdraw an order after a fixed wait. An order can also carry its own expiry time ([time in force, Nasdaq rule 4703](https://www.sec.gov/files/rules/sro/nasdaq/2025/34-104442-ex5.pdf)), which would look the same here. That is a reading of the pattern; the data shows the times, not the reasons.
- **No stock holds more than 6% of any of these ten.** The last column counts every stock with at least one order there. Some of those orders would be there without a timer, so it does not say how many stocks a timer covers. Neither number tells how many firms are behind a spike, because one firm can run the same program on every stock.
- **Not every spike is a round number.** Smaller ones near 2.503 s and 6.025 s have no explanation here.

The histogram also has a spike near 6.5 hours, the length of the regular session (9:30 to 16:00), as if orders placed at the open were withdrawn at the close.

The 20 largest spikes are in `results/spikes_2019-01-30.txt`. A bin counts as a spike if it has more than twice the orders of its surroundings, and at least 10 standard deviations of counting noise above them.

**Limits:** these spikes are of one trading day; three more days are compared below. All stocks and all hours are pooled. An order that was partly executed and then deleted counts as withdrawn. The data does not say who sent an order or why.

## Do the timers last?

The same search on three more days, six months, almost seven years and more than seven years later:

![Spectra of four trading days](../results/spectra_4_days.png)

Here brightness is the share of the day's orders in each spike, on the same scale for all four days. The ten largest spikes of January 2019, as extra orders in % of all orders of the day:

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
