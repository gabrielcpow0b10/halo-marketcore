# Running it

[Back to the README](../README.md)

## Build

~~~
cmake -B build
cmake --build build
ctest --test-dir build
~~~

The tests download GoogleTest. To build without them, add `-DBUILD_TESTING=OFF` to the first command.

## Data

Market data is not included in this repository. Download the sample file `01302019.NASDAQ_ITCH50.gz` (4.8 GB) from the public ITCH samples of Nasdaq at https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/ and place it in `data/`. The other three days are in the same place:

| Day | File | Size |
|---|---|---|
| 2019-07-30 | `07302019.NASDAQ_ITCH50.gz` | 3.7 GB |
| 2025-12-09 | `S120925-v50.txt.gz` | 7.9 GB |
| 2026-06-12 | `S061226-v50.txt.gz` | 17.9 GB |

## Run

~~~
gunzip -k data/01302019.NASDAQ_ITCH50.gz
./build/itch_count < data/01302019.NASDAQ_ITCH50
./build/itch_count_mmap data/01302019.NASDAQ_ITCH50
./build/itch_count_chunked data/01302019.NASDAQ_ITCH50
./build/itch_show_adds data/01302019.NASDAQ_ITCH50 AAPL
./build/itch_lifetimes data/01302019.NASDAQ_ITCH50 results/lifetimes_2019-01-30.csv > results/lifetimes_2019-01-30.txt
./build/itch_spikes data/01302019.NASDAQ_ITCH50 > results/spikes_2019-01-30.txt
./build/itch_book data/01302019.NASDAQ_ITCH50 > results/book_2019-01-30.txt
./build/itch_book data/01302019.NASDAQ_ITCH50 AAPL  # also shows the book of one stock
./build/itch_fills data/01302019.NASDAQ_ITCH50 > results/fills_2019-01-30.txt
./build/itch_withdraw data/01302019.NASDAQ_ITCH50 > results/withdraw_2019-01-30.txt
./build/itch_reactions data/01302019.NASDAQ_ITCH50 > results/reactions_2019-01-30.txt
python3 plots/plot_spectrum.py results/spikes_2019-01-30.txt results/lifetimes_2019-01-30.csv results/spectrum_2019-01-30.png  # needs matplotlib
python3 plots/plot_spectra.py results/spectra_4_days.png "January 30, 2019=results/spikes_2019-01-30.txt" "July 30, 2019=results/spikes_2019-07-30.txt" "December 9, 2025=results/spikes_2025-12-09.txt" "June 12, 2026 (SpaceX IPO)=results/spikes_2026-06-12.txt"
python3 plots/plot_reaction.py results/reaction_time.png "January 2019=results/withdraw_2019-01-30.txt" "July 2019=results/withdraw_2019-07-30.txt" "December 2025=results/withdraw_2025-12-09.txt" "June 2026=results/withdraw_2026-06-12.txt"
python3 plots/plot_lifetimes.py results/lifetimes_2019-01-30.csv results/lifetimes_2019-01-30.png  # needs matplotlib
python3 bench/run_bench.py data/01302019.NASDAQ_ITCH50
sudo -v && python3 bench/run_bench.py data/01302019.NASDAQ_ITCH50 --cold --out bench/results_cold.csv  # from the disk
ctest --test-dir build
~~~

With the four days in `data/`, unpacked, `tools/all_results.sh` writes every table in `results/` again. With a day, as in `tools/all_results.sh 2019-01-30`, it writes only the tables of that day.
