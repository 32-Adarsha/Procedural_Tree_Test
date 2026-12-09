"""Prints the memory budget (as a fraction of the dataset) that gives
on-demand loading as much memory as prefetching actually used.

Prefetched trees that finish during a frame wait outside the LRU cache until
the next frame, so prefetch runs can peak above their budget. Rerunning
on-demand with this larger budget separates the benefit of prefetching from
the benefit of the extra memory.

Usage: equal_memory_budget.py WARM_CSV
  WARM_CSV is bench2_io_warm.csv, written with the default budget (25 %).
"""
import csv
import sys

DEFAULT_BUDGET_FRACTION = 0.25


def main(path):
    with open(path, newline="") as f:
        rows = list(csv.DictReader(f))
    peak_mb = max(float(r["peak_mem_mb_mean"]) for r in rows
                  if r["method"] != "on_demand")
    dataset_mb = float(rows[0]["budget_mb"]) / DEFAULT_BUDGET_FRACTION
    print(f"{min(1.0, peak_mb / dataset_mb):.4f}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
