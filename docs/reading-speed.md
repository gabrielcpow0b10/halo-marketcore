# How fast can a full trading day be read?

[Back to the README](../README.md)

**Input:** NASDAQ TotalView-ITCH 5.0 sample file for 2019-01-30 (11.2 GB uncompressed, 368,366,634 messages).
**Machines:** a Mac mini (Apple M4, 16 GB of memory, macOS, Apple clang 21) and a Ryzen 7 8745HS (32 GB, Ubuntu 26.04, GCC 15.2). Release builds of the same source.
**Method:** 10 rounds after a discarded warm-up; every round runs all readers once in random order. Times are wall-clock, shown as mean ± 95% confidence interval (Student t).

## Mac mini

| Reader | Time (s) | Min to max (s) | M msg/s |
|---|---|---|---|
| gzip stream, `fread` per message | 13.46 ± 0.13 | 13.08 to 13.69 | 27.4 |
| `fread` per message | 13.39 ± 0.13 | 13.01 to 13.61 | 27.5 |
| `mmap`, whole file | 16.61 ± 0.15 | 16.26 to 16.85 | 22.2 |
| **8 MiB `read()` chunks** | **3.26 ± 0.01** | 3.25 to 3.30 | **113.0** |
| `cat` (no parsing) | 3.34 ± 0.02 | 3.32 to 3.38 | n/a |

Every reader returns the same message count. These programs only count messages; they do not maintain an order book. Raw timings are in `bench/results.csv`; `bench/results.json` records the commit, compiler, machine and SHA-256 of the input.

On this machine:

1. **Reading in chunks is 4.1x faster.** The original loop makes about 737 million `fread` calls, two per message. Reading 8 MiB at a time and parsing from memory removes that cost. The analysis programs read this way too.
2. **Decompression added no measurable time.** Paired by round, gzip minus uncompressed `fread` is 0.08 ± 0.10 s (95% CI), so no difference was detected here: `gunzip` runs in parallel in its own process.
3. **`mmap` is the slowest reader** for a single sequential pass on this machine. Page-fault cost is the likely cause, but it is not confirmed.
4. **`cat` is not the disk limit.** The chunked reader beats it by about 2% while also counting messages, so the true ceiling of the SSD is still unknown.
5. **These times are not a gift of the file cache.** With the cache emptied before every run, the chunked reader takes 3.31 ± 0.01 s and the order of the readers does not change.

**Limits:** the intervals describe one session, and sessions differ by more than the intervals. Two days earlier, with a previous version of the readers, `mmap` took 15.69 ± 0.10 s and `fread` 13.63 ± 0.12 s (`bench/results_2026-12-23.csv`). The chunked reader was also the fastest then, by 4.2x, and `mmap` the slowest.

## A second machine, and where the file is

The whole file fits in the memory of the Ryzen. After the first read, the system can serve it from there and never touch the disk. So it was measured twice: as it comes, and with the file cache emptied before every run (`--cold`).

| Reader | Mac mini, from disk (s) | Ryzen, from disk (s) | Ryzen, already in memory (s) |
|---|---|---|---|
| gzip stream, `fread` per message | 13.56 ± 0.17 | 31.24 ± 0.30 | 29.78 ± 0.05 |
| `fread` per message | 13.41 ± 0.08 | 8.63 ± 0.16 | 7.43 ± 0.09 |
| `mmap`, whole file | 15.81 ± 0.16 | 5.87 ± 0.03 | **0.88 ± <0.01** |
| 8 MiB `read()` chunks | **3.31 ± 0.01** | 5.79 ± 0.07 | 1.49 ± 0.01 |
| `cat` (no parsing) | 3.40 ± 0.01 | 3.56 ± 0.03 | 0.11 ± <0.01 |

1. **A reading speed has to say where the file was.** On the Ryzen, the same `mmap` program takes 0.88 s with the file in memory and 5.87 s when it has to come from the disk.
2. **There is no best reader for every machine.** `mmap` is the slowest way to read the uncompressed file on the Mac mini, and the fastest on the Ryzen when the file is in memory. From the disk of the Ryzen, `mmap` and chunks cannot be told apart: paired by round, `mmap` is 0.08 ± 0.09 s slower.
3. **Decompression is not always free.** On the Ryzen it adds 22.6 ± 0.3 s from the disk, against no detected difference on the Mac mini. The two systems ship different `gunzip` programs.
4. **The chunked reader leaves time on the table on the Ryzen.** `cat` reads the same file from the disk 2.2 ± 0.1 s faster. Reading and counting take turns in one thread; doing both at once is the obvious thing to try, and it has not been tried.

Processor, disk, system and compiler all change between the two machines, so this says which combination was faster, not why. The 0.11 s of `cat` would be about 100 GB/s: it is most likely not copying the file, so it is not a limit for the other readers.

Raw timings: `bench/results_m4_cold.csv`, `bench/results_ryzen.csv` and `bench/results_ryzen_cold.csv`, each with its `.json`.

**Same answers.** On January 30, 2019, `itch_reactions` and `itch_withdraw` print exactly the same text on both machines as the files in `results/`, byte for byte.

## The day at a glance

| Type | Message | Count |
|---|---|---|
| A | Add Order | 162,970,455 |
| D | Order Delete | 158,273,361 |
| U | Order Replace | 27,222,746 |
| E | Order Executed | 8,096,995 |
| X | Order Cancel | 4,669,874 |
| F | Add Order (MPID) | 1,725,898 |

There are about 20 new orders per execution; most orders are deleted before they trade.
