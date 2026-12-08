"""Merges the per-trial CSV files that run_benchmarks.sh collects in a
temporary folder into the final results/ files.

Every cold trial runs as its own benchmark process right after `sudo purge`,
so each trial writes its own small CSV. This script averages them.

Usage:
  merge_results.py bench1 TMP_DIR TRIALS COLD OUT_CSV
      TMP_DIR has b1_rest.csv and, if COLD is 1, b1_<mode>_<trial>.csv for
      the four cold modes. Writes one row per tree.
  merge_results.py bench2-cold TMP_DIR RUNS OUT_CSV CONFIG...
      TMP_DIR has b2_cold_<config>_<run>.csv (config with '/' -> '_').
      Writes one row per configuration.
"""
import csv
import math
import sys

COLD_MODES = ["cold_read", "cold_total", "nocache_read", "nocache_total"]
# bench1 columns that only cold trials fill in.
BENCH1_COLD_COLUMNS = ["cold_read_ms_mean", "cold_read_ms_std",
                       "cold_total_load_ms_mean", "nocache_read_ms_mean",
                       "nocache_read_ms_std", "nocache_total_load_ms_mean",
                       "cold_verified"]


def mean_std(values):
    """Mean and population standard deviation."""
    mean = sum(values) / len(values)
    return mean, math.sqrt(sum((x - mean) ** 2 for x in values) / len(values))


def fmt(x):
    return f"{x:.6g}"


def read_rows(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f))


def write_rows(path, rows):
    with open(path, "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        writer.writeheader()
        writer.writerows(rows)


def merge_bench1(tmp, trials, cold, out):
    rows = read_rows(f"{tmp}/b1_rest.csv")
    if not cold:
        for row in rows:
            row.update({column: "" for column in BENCH1_COLD_COLUMNS})
        write_rows(out, rows)
        return

    # trial_rows[mode][t] = all rows of trial t of that mode
    trial_rows = {mode: [read_rows(f"{tmp}/b1_{mode}_{t}.csv")
                         for t in range(1, trials + 1)]
                  for mode in COLD_MODES}

    for i, row in enumerate(rows):
        def values(mode, column):
            trials_of_mode = trial_rows[mode]
            # Every trial must list the trees in the same order.
            assert all(t[i]["tier"] == row["tier"] and
                       t[i]["variant"] == row["variant"] for t in trials_of_mode)
            return [float(t[i][column]) for t in trials_of_mode]

        mean, std = mean_std(values("cold_read", "cold_read_ms_mean"))
        row["cold_read_ms_mean"], row["cold_read_ms_std"] = fmt(mean), fmt(std)
        mean, _ = mean_std(values("cold_total", "cold_total_load_ms_mean"))
        row["cold_total_load_ms_mean"] = fmt(mean)
        mean, std = mean_std(values("nocache_read", "nocache_read_ms_mean"))
        row["nocache_read_ms_mean"], row["nocache_read_ms_std"] = fmt(mean), fmt(std)
        mean, _ = mean_std(values("nocache_total", "nocache_total_load_ms_mean"))
        row["nocache_total_load_ms_mean"] = fmt(mean)

        # The row is only verified if every trial of every mode was cold.
        all_cold = all(t[i]["cold_verified"] == "1"
                       for trials_of_mode in trial_rows.values()
                       for t in trials_of_mode)
        row["cold_verified"] = "1" if all_cold else "0"
    write_rows(out, rows)


def merge_bench2_cold(tmp, runs, out, configs):
    merged = []
    for config in configs:
        name = config.replace("/", "_")
        # Each run file has a single row: this configuration.
        run_rows = [read_rows(f"{tmp}/b2_cold_{name}_{r}.csv")[0]
                    for r in range(1, runs + 1)]
        row = dict(run_rows[0])
        for metric in ("wait_ms", "avg_frame_ms", "p95_frame_ms", "stalls_gt33ms"):
            mean, std = mean_std([float(r[f"{metric}_mean"]) for r in run_rows])
            row[f"{metric}_mean"], row[f"{metric}_std"] = fmt(mean), fmt(std)
        for column in ("peak_mem_mb_mean", "bytes_requested_mb_mean"):
            mean, _ = mean_std([float(r[column]) for r in run_rows])
            row[column] = fmt(mean)
        all_cold = all(r["cold_verified"] == "1" for r in run_rows)
        row["cold_verified"] = "1" if all_cold else "0"
        merged.append(row)
    write_rows(out, merged)


def main(args):
    if len(args) >= 5 and args[0] == "bench1":
        merge_bench1(args[1], int(args[2]), args[3] == "1", args[4])
    elif len(args) >= 4 and args[0] == "bench2-cold":
        merge_bench2_cold(args[1], int(args[2]), args[3], args[4:])
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
