#!/bin/sh
# Writes every table in results/ again. See docs/running.md for the files that
# it needs in data/. With no arguments it does the four days, all at the same
# time; with some, only those days, for example: tools/all_results.sh 2019-01-30
set -eu
cd "$(dirname "$0")/.."

file_of() {  # day
    case $1 in
        2019-01-30) echo data/01302019.NASDAQ_ITCH50 ;;
        2019-07-30) echo data/07302019.NASDAQ_ITCH50 ;;
        2025-12-09) echo data/S120925-v50.txt ;;
        2026-06-12) echo data/S061226-v50.txt ;;
        *) echo "error: no data for $1" >&2; return 1 ;;
    esac
}

tables() {  # day
    data=$(file_of "$1")
    ./build/itch_lifetimes "$data" "results/lifetimes_$1.csv" > "results/lifetimes_$1.txt"
    for table in spikes book fills withdraw reactions; do
        "./build/itch_$table" "$data" > "results/${table}_$1.txt"
    done
    echo "$1 done"
}

[ $# -gt 0 ] || set -- 2019-01-30 2019-07-30 2025-12-09 2026-06-12
jobs=
for day in "$@"; do
    tables "$day" &
    jobs="$jobs $!"
done
for job in $jobs; do wait "$job"; done
