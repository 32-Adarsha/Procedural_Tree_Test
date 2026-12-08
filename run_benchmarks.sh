#!/usr/bin/env bash
# Builds the project, runs the unit tests, then runs both benchmarks and writes
# verified results to results/ (see README.md for what each file contains).
#
# Usage: ./run_benchmarks.sh [--quick] [--no-cold] [--skip-build]
#   --quick       fewer variants, runs and trials (~2-3 min) for a smoke test
#   --no-cold     skip cold-SSD measurements, so no sudo password is needed
#   --skip-build  reuse the existing build-release/ instead of running ./build.sh
#
# Cold measurements empty the macOS file cache with `sudo purge` before every
# trial, so the script asks for your (administrator) password once.
set -euo pipefail
cd "$(dirname "$0")"

QUICK=0
COLD=1
BUILD=1
for arg in "$@"; do
  case "$arg" in
    --quick) QUICK=1 ;;
    --no-cold) COLD=0 ;;
    --skip-build) BUILD=0 ;;
    -h|--help) sed -n '2,11p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "Unknown option: $arg (see ./run_benchmarks.sh --help)" >&2; exit 1 ;;
  esac
done

if [[ $QUICK -eq 1 ]]; then
  B1_VARIANTS=5; B1_RUNS=2; TRIALS=2; B2_RUNS=1
else
  B1_VARIANTS=20; B1_RUNS=5; TRIALS=5; B2_RUNS=5
fi
BIN=build-release
DATA=bench_data
OUT=results
TMP=results/tmp_runs
OUTPUTS=(bench1_io_verified.csv bench2_io_cold.csv bench2_io_warm.csv
         bench2_warm_equal_mem.csv run_info.txt summary.txt)

step() { printf '\n==> %s\n' "$*"; }
die() { printf '\nERROR: %s\n' "$*" >&2; exit 1; }

[[ "$(uname -s)" == "Darwin" ]] || die "This project only runs on macOS."
command -v python3 >/dev/null || die "python3 not found. Run ./setup.sh first."

# ------------------------------------------------------------------ 1. sudo --
# Ask for the password first, so the run can continue unattended afterwards.
KEEPALIVE_PID=""
cleanup() {
  if [[ -n "$KEEPALIVE_PID" ]]; then
    kill "$KEEPALIVE_PID" 2>/dev/null || true
    sudo -k 2>/dev/null || true
  fi
}
trap cleanup EXIT
if [[ $COLD -eq 1 ]]; then
  step "Cold-cache measurements need 'sudo purge' (empties the macOS file cache)"
  echo "Please enter your password if asked (use --no-cold to skip cold measurements)."
  sudo -v || die "sudo is required for cold measurements; rerun with --no-cold to skip them."
  # Keep the sudo timestamp fresh until the script ends.
  ( while true; do sudo -n true; sleep 50; kill -0 "$$" 2>/dev/null || exit; done ) 2>/dev/null &
  KEEPALIVE_PID=$!
  disown "$KEEPALIVE_PID" 2>/dev/null || true  # no "Terminated" notice when it is stopped
fi
purge_cache() { sudo -n purge || die "'sudo purge' failed."; }

# ---------------------------------------------------------------- 2. build --
if [[ $BUILD -eq 1 ]]; then
  step "Building and testing (./build.sh)"
  bash ./build.sh
fi
for exe in benchmark1 benchmark2; do
  [[ -x "$BIN/$exe" ]] || die "$BIN/$exe not found. Run ./build.sh first."
done

rm -rf "$TMP"
mkdir -p "$TMP" "$OUT"
for f in "${OUTPUTS[@]}"; do rm -f "$OUT/$f"; done

# ------------------------------------------------------------- 3. dataset --
if [[ $(find "$DATA" -name '*.tmesh' 2>/dev/null | wc -l) -lt 60 ]]; then
  step "Generating the 60 test meshes into $DATA/ (about 500 MB)"
  "$BIN/benchmark1" --mode rest --runs 1 --variants 20 --data-dir "$DATA" \
    --out "$TMP/seed.csv" > "$TMP/seed.log" || die "Mesh generation failed (see $TMP/seed.log)."
fi

# ----------------------------------------------------------- 4. benchmark 1 --
B1_COMMON=(--skip-save --data-dir "$DATA" --variants "$B1_VARIANTS")
if [[ $COLD -eq 1 ]]; then
  for mode in cold_read cold_total nocache_read nocache_total; do
    step "Benchmark 1: $TRIALS independent '$mode' trials, cache purged before each"
    for ((r = 1; r <= TRIALS; r++)); do
      purge_cache
      "$BIN/benchmark1" "${B1_COMMON[@]}" --mode "$mode" --runs 1 \
        --out "$TMP/b1_${mode}_$r.csv" > "$TMP/b1_${mode}_$r.log" ||
        die "benchmark1 --mode $mode failed (see $TMP/b1_${mode}_$r.log)."
      echo "  trial $r/$TRIALS: $(grep 'Cold check' "$TMP/b1_${mode}_$r.log" || true)"
    done
  done
fi

step "Benchmark 1: generation, warm loads and GPU upload ($B1_RUNS runs)"
"$BIN/benchmark1" "${B1_COMMON[@]}" --mode rest --runs "$B1_RUNS" \
  --out "$TMP/b1_rest.csv" > "$TMP/b1_rest.log" || die "benchmark1 --mode rest failed (see $TMP/b1_rest.log)."

python3 -I - "$TMP" "$TRIALS" "$COLD" "$OUT/bench1_io_verified.csv" <<'PY'
import csv, math, sys
tmp, trials, cold, out = sys.argv[1], int(sys.argv[2]), sys.argv[3] == "1", sys.argv[4]
COLD_COLS = ["cold_read_ms_mean", "cold_read_ms_std", "cold_total_load_ms_mean",
             "nocache_read_ms_mean", "nocache_read_ms_std",
             "nocache_total_load_ms_mean", "cold_verified"]

def stats(vals):
    m = sum(vals) / len(vals)
    return m, math.sqrt(sum((x - m) ** 2 for x in vals) / len(vals))

rest = list(csv.DictReader(open(f"{tmp}/b1_rest.csv")))
trial = {}
if cold:
    for mode in ("cold_read", "cold_total", "nocache_read", "nocache_total"):
        trial[mode] = [list(csv.DictReader(open(f"{tmp}/b1_{mode}_{r}.csv")))
                       for r in range(1, trials + 1)]

with open(out, "w", newline="") as f:
    w = csv.DictWriter(f, fieldnames=list(rest[0].keys()))
    w.writeheader()
    for i, row in enumerate(rest):
        if not cold:
            row.update({k: "" for k in COLD_COLS})
            w.writerow(row)
            continue
        def values(mode, key):
            runs = trial[mode]
            assert all(r[i]["tier"] == row["tier"] and r[i]["variant"] == row["variant"] for r in runs)
            return [float(r[i][key]) for r in runs]
        m, s = stats(values("cold_read", "cold_read_ms_mean"))
        row["cold_read_ms_mean"], row["cold_read_ms_std"] = f"{m:.6g}", f"{s:.6g}"
        row["cold_total_load_ms_mean"] = f"{stats(values('cold_total', 'cold_total_load_ms_mean'))[0]:.6g}"
        m, s = stats(values("nocache_read", "nocache_read_ms_mean"))
        row["nocache_read_ms_mean"], row["nocache_read_ms_std"] = f"{m:.6g}", f"{s:.6g}"
        row["nocache_total_load_ms_mean"] = f"{stats(values('nocache_total', 'nocache_total_load_ms_mean'))[0]:.6g}"
        ok = all(r[i]["cold_verified"] == "1" for runs in trial.values() for r in runs)
        row["cold_verified"] = "1" if ok else "0"
        w.writerow(row)
PY

# ----------------------------------------------------------- 5. benchmark 2 --
B2_COMMON=(--data-dir "$DATA" --runs "$B2_RUNS")
if [[ $COLD -eq 1 ]]; then
  # macOS keeps part of a file read with F_NOCACHE in the cache, so every cold
  # simulation gets its own purge (benchmark2 refuses to run otherwise).
  CONFIGS=$("$BIN/benchmark2" --only cold --list-configs)
  for cfg in $CONFIGS; do
    step "Benchmark 2 (cold SSD): $cfg, $B2_RUNS runs, cache purged before each"
    for ((r = 1; r <= B2_RUNS; r++)); do
      purge_cache
      log="$TMP/b2_cold_${cfg//\//_}_$r"
      "$BIN/benchmark2" --data-dir "$DATA" --only cold --config "$cfg" --runs 1 \
        --out "$log.csv" > "$log.log" 2>&1 ||
        { tail -3 "$log.log" >&2; die "benchmark2 cold $cfg failed."; }
    done
  done
  python3 -I - "$TMP" "$B2_RUNS" "$OUT/bench2_io_cold.csv" $CONFIGS <<'PY'
import csv, math, sys
tmp, runs, out, configs = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4:]

def stats(vals):
    m = sum(vals) / len(vals)
    return m, math.sqrt(sum((x - m) ** 2 for x in vals) / len(vals))

rows = []
for cfg in configs:
    trials = [next(csv.DictReader(open(f"{tmp}/b2_cold_{cfg.replace('/', '_')}_{r}.csv")))
              for r in range(1, runs + 1)]
    row = dict(trials[0])
    for key in ("wait_ms", "avg_frame_ms", "p95_frame_ms", "stalls_gt33ms"):
        m, s = stats([float(t[f"{key}_mean"]) for t in trials])
        row[f"{key}_mean"], row[f"{key}_std"] = f"{m:.6g}", f"{s:.6g}"
    for key in ("peak_mem_mb_mean", "bytes_requested_mb_mean"):
        row[key] = f"{stats([float(t[key]) for t in trials])[0]:.6g}"
    row["cold_verified"] = "1" if all(t["cold_verified"] == "1" for t in trials) else "0"
    rows.append(row)

with open(out, "w", newline="") as f:
    w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
    w.writeheader()
    w.writerows(rows)
PY
fi

step "Benchmark 2: streaming from the page cache (warm)"
"$BIN/benchmark2" "${B2_COMMON[@]}" --only warm --out "$OUT/bench2_io_warm.csv" \
  > "$TMP/b2_warm.log" 2>&1 || { tail -3 "$TMP/b2_warm.log" >&2; die "benchmark2 --only warm failed."; }

EQUAL_FRAC=$(python3 -I - "$OUT/bench2_io_warm.csv" <<'PY'
import csv, sys
rows = list(csv.DictReader(open(sys.argv[1])))
peak = max(float(r["peak_mem_mb_mean"]) for r in rows if r["method"] != "on_demand")
dataset_mb = float(rows[0]["budget_mb"]) / 0.25
print(f"{min(1.0, peak / dataset_mb):.4f}")
PY
)
step "Benchmark 2: warm, budget raised to the largest prefetch peak ($EQUAL_FRAC of dataset) for an equal-memory comparison"
"$BIN/benchmark2" "${B2_COMMON[@]}" --only warm --budget-frac "$EQUAL_FRAC" \
  --out "$OUT/bench2_warm_equal_mem.csv" > "$TMP/b2_equal.log" 2>&1 ||
  { tail -3 "$TMP/b2_equal.log" >&2; die "benchmark2 equal-memory run failed."; }

# ------------------------------------------------------------ 6. provenance --
{
  echo "date:          $(date)"
  echo "git commit:    $(git rev-parse HEAD 2>/dev/null || echo 'n/a (not a git checkout)')"
  if git rev-parse --git-dir >/dev/null 2>&1; then
    # Modified tracked files outside results/ (the run's own outputs don't count).
    echo "uncommitted:   $(git status --porcelain --untracked-files=no -- . ':(exclude)results' | wc -l | tr -d ' ') changed files"
  else
    echo "uncommitted:   n/a"
  fi
  echo "cpu:           $(sysctl -n machdep.cpu.brand_string)"
  echo "memory:        $(( $(sysctl -n hw.memsize) / 1073741824 )) GB"
  echo "ssd:           $(system_profiler SPNVMeDataType 2>/dev/null | awk -F': ' '/Model:/{print $2; exit}')"
  echo "macOS:         $(sw_vers -productVersion)"
  echo "compiler:      $(clang++ --version | head -1)"
  echo "build:         $(grep '^CMAKE_BUILD_TYPE' "$BIN/CMakeCache.txt" | cut -d= -f2) (-O3)"
  echo "options:       quick=$QUICK cold=$COLD bench1_variants=$B1_VARIANTS bench1_runs=$B1_RUNS cold_trials=$TRIALS bench2_runs=$B2_RUNS"
} > "$OUT/run_info.txt"

# --------------------------------------------------- 7. verify + summarize --
if ! python3 -I - "$OUT" "$COLD" <<'PY' | tee "$OUT/summary.txt"
import csv, os, sys
out, cold = sys.argv[1], sys.argv[2] == "1"
b1 = list(csv.DictReader(open(f"{out}/bench1_io_verified.csv")))

def tier_mean(tier, key):
    vals = [float(r[key]) for r in b1 if r["tier"] == tier and r[key] != ""]
    return sum(vals) / len(vals) if vals else float("nan")

tiers = ["small", "medium", "large"]
print("Benchmark 1: mean time per tree in ms (lower is better)")
print(f"  {'':42s}" + "".join(f"{t:>10s}" for t in tiers))
rows = [("size on disk (MB)", None),
        ("generate on CPU (-O3)", "gen_ms_mean"),
        ("load, cold SSD (purged)", "cold_total_load_ms_mean"),
        ("load, warm (page cache)", "warm_total_load_ms_mean"),
        ("read only, F_NOCACHE after purge", "nocache_read_ms_mean"),
        ("GPU upload", "gpu_upload_ms_mean")]
for label, key in rows:
    if key is None:
        vals = [tier_mean(t, "file_bytes") / 1e6 for t in tiers]
    else:
        vals = [tier_mean(t, key) for t in tiers]
    print(f"  {label:42s}" + "".join(f"{v:10.3f}" for v in vals))

def b2(name):
    path = f"{out}/{name}"
    if not os.path.exists(path):
        return {}
    return {(r["movement"], r["method"]): r for r in csv.DictReader(open(path))}

cold2, warm2, eq2 = b2("bench2_io_cold.csv"), b2("bench2_io_warm.csv"), b2("bench2_warm_equal_mem.csv")
budget = float(next(iter(warm2.values()))["budget_mb"])
eq_budget = float(next(iter(eq2.values()))["budget_mb"])
print(f"\nBenchmark 2: total wait for assets in ms (lower is better); budget {budget:.0f} MB")
print(f"  {'movement / method':28s}{'cold':>10s}{'warm':>10s}{'peak MB':>10s}"
      f"{'on-demand @ ' + format(eq_budget, '.0f') + ' MB':>22s}")
for key, r in warm2.items():
    c = cold2.get(key)
    e = eq2.get(key)
    # Equal-memory column: on-demand only (prefetch rows overshoot their budget again).
    equal = f"{float(e['wait_ms_mean']):22.1f}" if e and key[1] == "on_demand" else f"{'-':>22s}"
    print(f"  {key[0] + ' / ' + key[1]:28s}"
          f"{(float(c['wait_ms_mean']) if c else float('nan')):10.1f}"
          f"{float(r['wait_ms_mean']):10.1f}{float(r['peak_mem_mb_mean']):10.1f}" + equal)
print("  (prefetch trees that finish mid-frame join the cache at the next frame, so prefetch rows")
print("   can peak above the budget; the last column gives on-demand that much memory)")

problems = []
if cold:
    if any(r["cold_verified"] != "1" for r in b1):
        problems.append("bench1: some cold/no-cache rows were not cold (cold_verified=0)")
    if any(r["cold_verified"] != "1" for r in cold2.values()):
        problems.append("bench2: cold rows were not cold (cold_verified=0)")
print("\nCold check: " + ("; ".join(problems) if problems else
      ("all cold measurements verified cold" if cold else "skipped (--no-cold)")))
sys.exit(1 if problems else 0)
PY
then
  die "Some 'cold' results were not cold. See $OUT/summary.txt; close other apps and rerun."
fi

rm -rf "$TMP"
echo
echo "Done. Results in $OUT/:"
for f in "${OUTPUTS[@]}"; do
  if [[ -f "$OUT/$f" ]]; then echo "  $OUT/$f"; fi
done
