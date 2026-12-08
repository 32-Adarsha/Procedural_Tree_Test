#!/usr/bin/env bash
set -euo pipefail

# Verified isolated I/O benchmark runner.
# Runs `sudo purge` outside all timers before EACH independent cold trial
# so cold_read and cold_total never warm the cache for each other or across runs.

cd "$(dirname "$0")"
mkdir -p results/tmp_runs

echo "=== 1) Running 5 independent purged cold_read trials ==="
for r in 1 2 3 4 5; do
  sudo purge
  ./build/benchmark1 --skip-save --mode cold_read --runs 1 --out "results/tmp_runs/b1_cold_read_${r}.csv"
done

echo "=== 2) Running 5 independent purged cold_total trials ==="
for r in 1 2 3 4 5; do
  sudo purge
  ./build/benchmark1 --skip-save --mode cold_total --runs 1 --out "results/tmp_runs/b1_cold_total_${r}.csv"
done

echo "=== 3) Running warm, F_NOCACHE, gen, and GPU upload (5 runs) ==="
./build/benchmark1 --skip-save --mode rest --runs 5 --out results/tmp_runs/b1_rest.csv

echo "=== 4) Merging into results/bench1_io_verified.csv ==="
python3 - << 'EOF'
import csv, math

def stats(vals):
    m = sum(vals) / len(vals)
    s = math.sqrt(sum((x - m) ** 2 for x in vals) / len(vals))
    return m, s

with open("results/tmp_runs/b1_rest.csv") as f:
    rest_rows = list(csv.DictReader(f))

cold_read_runs = []
cold_total_runs = []
for r in range(1, 6):
    with open(f"results/tmp_runs/b1_cold_read_{r}.csv") as f:
        cold_read_runs.append(list(csv.DictReader(f)))
    with open(f"results/tmp_runs/b1_cold_total_{r}.csv") as f:
        cold_total_runs.append(list(csv.DictReader(f)))

fieldnames = list(rest_rows[0].keys())
with open("results/bench1_io_verified.csv", "w", newline="") as f:
    w = csv.DictWriter(f, fieldnames=fieldnames)
    w.writeheader()
    for i, row in enumerate(rest_rows):
        cr_vals = [float(run[i]["cold_read_ms_mean"]) for run in cold_read_runs]
        ct_vals = [float(run[i]["cold_total_load_ms_mean"]) for run in cold_total_runs]
        cr_m, cr_s = stats(cr_vals)
        ct_m, _ = stats(ct_vals)
        row["cold_read_ms_mean"] = f"{cr_m:.6g}"
        row["cold_read_ms_std"] = f"{cr_s:.6g}"
        row["cold_total_load_ms_mean"] = f"{ct_m:.6g}"
        w.writerow(row)
EOF

rm -rf results/tmp_runs

echo "=== 5) Running Benchmark 2 (purged cold vs. warmed) ==="
sudo purge
./build/benchmark2 --only cold --out results/bench2_io_cold_purged_v2.csv
./build/benchmark2 --only warm --out results/bench2_io_warm_v2.csv

echo "Done! Saved verified results to:"
echo "  code/results/bench1_io_verified.csv"
echo "  code/results/bench2_io_cold_purged_v2.csv"
echo "  code/results/bench2_io_warm_v2.csv"
