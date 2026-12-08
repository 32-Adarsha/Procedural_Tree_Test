"""Prints the short summary table of a benchmark run (run_benchmarks.sh saves
it as results/summary.txt) and checks that every cold measurement was cold.

Usage: summarize.py RESULTS_DIR COLD
  COLD is 1 if cold measurements were taken (0 with --no-cold).
Exit code 1 if some "cold" result was not actually cold.
"""
import csv
import os
import sys

TIERS = ["small", "medium", "large"]
BENCH1_ROWS = [
    ("size on disk (MB)", None),
    ("generate on CPU (-O3)", "gen_ms_mean"),
    ("load, cold SSD (purged)", "cold_total_load_ms_mean"),
    ("load, warm (page cache)", "warm_total_load_ms_mean"),
    ("read only, F_NOCACHE after purge", "nocache_read_ms_mean"),
    ("GPU upload", "gpu_upload_ms_mean"),
]


def read_rows(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f))


def tier_mean(rows, tier, column):
    """Mean of a column over the trees of one tier (NaN if it is empty)."""
    values = [float(r[column]) for r in rows
              if r["tier"] == tier and r[column] != ""]
    return sum(values) / len(values) if values else float("nan")


def print_bench1(rows):
    print("Benchmark 1: mean time per tree in ms (lower is better)")
    print(f"  {'':42s}" + "".join(f"{t:>10s}" for t in TIERS))
    for label, column in BENCH1_ROWS:
        if column is None:
            values = [tier_mean(rows, t, "file_bytes") / 1e6 for t in TIERS]
        else:
            values = [tier_mean(rows, t, column) for t in TIERS]
        print(f"  {label:42s}" + "".join(f"{v:10.3f}" for v in values))


def read_bench2(path):
    """Rows keyed by (movement, method); {} if the file does not exist."""
    if not os.path.exists(path):
        return {}
    return {(r["movement"], r["method"]): r for r in read_rows(path)}


def print_bench2(cold, warm, equal_mem):
    budget = float(next(iter(warm.values()))["budget_mb"])
    equal_budget = float(next(iter(equal_mem.values()))["budget_mb"])
    equal_title = f"on-demand @ {equal_budget:.0f} MB"

    print(f"\nBenchmark 2: total wait for assets in ms (lower is better); "
          f"budget {budget:.0f} MB")
    print(f"  {'movement / method':28s}{'cold':>10s}{'warm':>10s}"
          f"{'peak MB':>10s}{equal_title:>22s}")
    for key, row in warm.items():
        cold_wait = float(cold[key]["wait_ms_mean"]) if key in cold else float("nan")
        # Equal-memory column: on-demand only (prefetch rows overshoot
        # their budget again).
        if key in equal_mem and key[1] == "on_demand":
            equal = f"{float(equal_mem[key]['wait_ms_mean']):22.1f}"
        else:
            equal = f"{'-':>22s}"
        print(f"  {key[0] + ' / ' + key[1]:28s}{cold_wait:10.1f}"
              f"{float(row['wait_ms_mean']):10.1f}"
              f"{float(row['peak_mem_mb_mean']):10.1f}" + equal)
    print("  (prefetch trees that finish mid-frame join the cache at the next frame, so prefetch rows")
    print("   can peak above the budget; the last column gives on-demand that much memory)")


def cold_problems(bench1, bench2_cold):
    problems = []
    if any(r["cold_verified"] != "1" for r in bench1):
        problems.append("bench1: some cold/no-cache rows were not cold (cold_verified=0)")
    if any(r["cold_verified"] != "1" for r in bench2_cold.values()):
        problems.append("bench2: cold rows were not cold (cold_verified=0)")
    return problems


def main(out, cold):
    bench1 = read_rows(f"{out}/bench1_io_verified.csv")
    bench2_cold = read_bench2(f"{out}/bench2_io_cold.csv")
    print_bench1(bench1)
    print_bench2(bench2_cold, read_bench2(f"{out}/bench2_io_warm.csv"),
                 read_bench2(f"{out}/bench2_warm_equal_mem.csv"))

    problems = cold_problems(bench1, bench2_cold) if cold else []
    if problems:
        print("\nCold check: " + "; ".join(problems))
    elif cold:
        print("\nCold check: all cold measurements verified cold")
    else:
        print("\nCold check: skipped (--no-cold)")
    return 1 if problems else 0


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1], sys.argv[2] == "1"))
