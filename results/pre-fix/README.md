# Results from before the correctness fixes

These CSVs were produced by earlier versions of the benchmarks, before the
fixes on branch `fix/benchmark-correctness`. They are kept for comparison only. New,
verified results are written to `results/` by `./run_benchmarks.sh`.

The mesh geometry in every file (`vertices`, `triangles`, `file_bytes`) is
reproduced exactly by the current code, so the files are genuine outputs of
this project. The problems below are about what some timing columns measured.

## Problems that apply to several files

| Problem | Affected files | Effect |
|---|---|---|
| `nocache_*` columns were measured on files already in the page cache. `F_NOCACHE` does not bypass cached pages, so these are warm reads, not SSD reads. | all `bench1_io_*.csv` | `nocache_read` ≈ `warm_read` (large tier: 2.35 vs 2.49 ms in `bench1_io_verified.csv`) |
| `peak_cache_mb` ignores prefetched meshes waiting outside the cache (unbounded). | all `bench2_*.csv` | Prefetch strategies used up to ~218 MB more than the stated 25 % budget; random-movement prefetch only looked better because of that extra memory. |

## Per file

| File | Cold columns really cold? | Notes |
|---|---|---|
| `bench1_results.csv`, `bench1_preview.csv` | No | Unoptimized (`-O0`) build: generation 305 ms vs ~9.5 ms optimized (large tier). "Cold" load used `F_NOCACHE` on cached files: 10.7 ms cold vs 10.8 ms warm. |
| `bench1_io_isolated.csv`, `bench1_io_isolated_purged.csv` | Partly at best | Large-tier cold read 5.3 ms vs 15.3 ms when purging before every trial, so many reads were served from the cache. How they were produced is not recorded. |
| `bench1_io_verified.csv` | Yes (`cold_*`) | Purge before every trial. `nocache_*` columns are warm (see above). |
| `bench2_results.csv`, `bench2_5ms.csv`, `bench2_16ms.csv`, `bench2_purged.csv` | No | Cold ≈ warm (ratios 0.7–1.3, sometimes "cold" faster than warm): no purge, or the dataset was warmed earlier in the same run. |
| `bench2_io_cold_purged.csv`, `bench2_io_warm.csv` | Probably | Cold slower than warm (866 vs 582 ms), but how they were produced is not recorded. |
| `bench2_io_cold_purged_v2.csv`, `bench2_io_warm_v2.csv` | Yes | Purged, cold configs run on their own. Prefetch rows still have the memory-accounting problem above. |
