# Benchmark Correctness & Bug Fixes Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Fix the crash/robustness bugs, make the tests meaningful in every build, and make both benchmarks measure what their labels claim, with self-checks that refuse to produce mislabeled results.

**Architecture:** Small targeted fixes in the generator, binary I/O and prefetcher; a new page-cache residency helper (`mincore`) that the benchmarks use to *verify* a read is cold instead of trusting `sudo purge`; prefetched data is moved into the LRU cache so all strategies share one memory budget; the runner script builds Release itself and records provenance.

**Tech Stack:** C++17, CMake ≥ 3.16, macOS (Apple Silicon), glm 1.0.3, glfw 3.5.1, Dear ImGui @ `0ff810038dae8da18be7556bef69c75b485b5196`, POSIX I/O, `F_NOCACHE`, `mincore`.

**Spec:** Audit findings from the 2026-12-08 review session, restated in *Background* below.

## Background (audit findings this plan fixes)

1. `[` before the first `F` (e.g. axiom `[X]F`) → null read at `Shape/TreeGenerator.cpp:85`; GUI lets users type rules.
2. Header counts are trusted: a header claiming 2^40 vertices → ~40 TB zero-fill → SIGKILL.
3. `BackgroundPrefetcher::reset()` deadlocks when items are still queued.
4. Tests put side effects inside `assert`; in Release the save/load calls are compiled out and tests pass vacuously.
5. No default build type → `-O0` → generation ~35× slower (266 ms vs 7.7 ms, large tier); `vendor/imgui` is a gitlink with no `.gitmodules`; `build/`, `.cache/`, `.DS_Store` are tracked despite `.gitignore`.
6. Bench 1 `nocache_*` columns are measured on already-cached files (≈ warm: 2.35 vs 2.49 ms large tier). `F_NOCACHE` does not bypass pages already in the cache.
7. Bench 2: prefetched meshes sit in an unbounded `ready_` map outside the 25 % budget (up to 218 MB extra; `peak_cache_mb` reports 120 MB). With equal memory, random-movement prefetch has no advantage (92 vs 96 ms).
8. Bench 2 without `--only` warms the dataset mid-run, so later "cold" rows are warm; four committed CSVs have cold ≈ warm.
9. A failed load in Bench 2 silently skips the asset (makes wait time look smaller).
10. "GPU upload" timing includes buffer deletion.
11. README claims camera control, rule presets and shadows; none exist.

## Global Constraints

- Platform: macOS on Apple Silicon, Homebrew prefix `/opt/homebrew`.
- The `.tmesh` v1 format (56-byte header: `uint32 magic=0x54524545, uint32 version=1, 6× uint64 counts`, then trunk/leaves/flowers vertices+indices) must not change; existing files stay loadable.
- Geometry for the benchmark parameter sets must stay bit-identical (the committed CSVs' `vertices`/`triangles`/`file_bytes` columns must still match).
- "Cold" means page-cache residency ≤ `kColdResidencyMax = 0.05` (5 %) immediately before the timed read.
- Tests never put side-effecting calls inside `assert`; they use `CHECK` (Task 1).
- Developer build dirs: `build-release/` (`-DCMAKE_BUILD_TYPE=Release`) and `build-asan/` (`-DCMAKE_BUILD_TYPE=Debug "-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer"`); both gitignored.
- All work happens on local branch `fix/benchmark-correctness`; nothing is pushed.

## Review Focus

1. **Benchmarks run on cached data while labeled cold:** must abort (Bench 2) or flag `cold_verified=0` (Bench 1), never silently report. Tests: Task 7 Step 5, Task 8 Step 4.
2. **Benchmarks built unoptimized:** must refuse to run unless `--allow-unoptimized`. Test: Task 2 Step 3.
3. **User-typed L-system rules:** `[` before `F`, or rules that explode in length, must not crash. Tests: Task 3 Step 1.
4. **Missing or corrupt asset during Bench 2:** must exit 1, never be silently skipped. Test: Task 8 Step 5.
5. **Hostile `.tmesh` headers (huge counts, overflow, trailing bytes):** must return `false` without allocating. Tests: Task 4 Step 1.

---

### Task 1: Always-on test checks

**Files:**
- Create: `tests/check.h`
- Modify: `tests/test_mesh_io.cpp`, `tests/test_streamer.cpp` (replace every `assert(`)

**Interfaces:**
- Produces: macro `CHECK(expr)`, used by every test file in later tasks.

- [ ] **Step 0: Create the branch**

Run: `git switch -c fix/benchmark-correctness`

- [ ] **Step 1: Prove the current Release tests are vacuous**

Run: `cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release && cmake --build build-release -j 8 && objdump -d --disassemble-symbols=_main build-release/test_mesh_io | grep -c saveTreeMeshBinary`
Expected: `0`

- [ ] **Step 2: Add `tests/check.h`**

```cpp
#pragma once
#include <cstdio>
#include <cstdlib>
#define CHECK(expr)                                                            \
  do {                                                                         \
    if (!(expr)) {                                                             \
      std::fprintf(stderr, "CHECK failed: %s (%s:%d)\n", #expr, __FILE__,      \
                   __LINE__);                                                  \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)
```

Replace `#include <cassert>` with `#include "check.h"` and every `assert(` with `CHECK(` in both test files.

- [ ] **Step 3: Verify the checks now survive Release**

Run: `cmake --build build-release -j 8 && objdump -d --disassemble-symbols=_main build-release/test_mesh_io | grep -c saveTreeMeshBinary && ctest --test-dir build-release --output-on-failure`
Expected: count `1`, then `100% tests passed out of 2`

- [ ] **Step 4: Commit**: `git add tests && git commit -m "test: use always-on CHECK instead of assert"`

---

### Task 2: Build configuration and benchmark optimization guard

**Files:**
- Modify: `CMakeLists.txt:1-8` (default build type)
- Create: `.gitmodules`
- Modify: `.gitignore` (add `build-*/`)
- Modify: `include/helper.h` (add `kOptimizedBuild`)
- Modify: `src/benchmark1.cpp` and `src/benchmark2.cpp` `main()` (guard + `--allow-unoptimized`)

**Interfaces:**
- Produces: `inline constexpr bool kOptimizedBuild` in `helper.h` (true iff `__OPTIMIZE__` is defined); CLI flag `--allow-unoptimized` on both benchmarks; exit code `2` = refused unoptimized build.

- [ ] **Step 1: Show the defaults are wrong**

Run: `cmake -S . -B /tmp/ptt-defcheck >/dev/null && grep '^CMAKE_BUILD_TYPE' /tmp/ptt-defcheck/CMakeCache.txt; git submodule status`
Expected: `CMAKE_BUILD_TYPE:STRING=` (empty); `fatal: no submodule mapping found in .gitmodules for path 'vendor/imgui'`

- [ ] **Step 2: Implement**

- In `CMakeLists.txt`, right after `project(...)`: if neither `CMAKE_BUILD_TYPE` nor `CMAKE_CONFIGURATION_TYPES` is set, set `CMAKE_BUILD_TYPE` to `Release` (CACHE STRING, FORCE).
- `.gitmodules`: `[submodule "vendor/imgui"]`, `path = vendor/imgui`, `url = https://github.com/ocornut/imgui.git`.
- In both benchmark `main()`s, before any work: if `!kOptimizedBuild && !allowUnoptimized`, print `Refusing to benchmark an unoptimized build. Configure with -DCMAKE_BUILD_TYPE=Release or pass --allow-unoptimized.` to stderr and `return 2`. `benchmark2`'s argument loop (`src/benchmark2.cpp:224-242`) only accepts flag/value pairs; restructure it so boolean flags work.
- Untrack generated files: `git rm -r --cached build .cache .DS_Store`.

- [ ] **Step 3: Verify**

Run: `rm -rf /tmp/ptt-defcheck && cmake -S . -B /tmp/ptt-defcheck >/dev/null && grep '^CMAKE_BUILD_TYPE' /tmp/ptt-defcheck/CMakeCache.txt; git submodule status; cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer" >/dev/null && cmake --build build-asan -j 8 && ./build-asan/benchmark1 --variants 1 --runs 1 --out /tmp/x.csv; echo "exit=$?"`
Expected: `CMAKE_BUILD_TYPE:STRING=Release`; ` 0ff810038dae8da18be7556bef69c75b485b5196 vendor/imgui ...`; the refusal message and `exit=2`

- [ ] **Step 4: Commit**: `git add -A CMakeLists.txt .gitmodules .gitignore include/helper.h src && git commit -m "build: default to Release, register imgui submodule, refuse unoptimized benchmarks"`

---

### Task 3: Generator: branch-before-forward crash, expansion cap, shared params

**Files:**
- Create: `include/BenchParams.h` (move `makeVariantParams` out of `src/benchmark1.cpp:45-57`)
- Modify: `include/TreeMeshData.h` (add `kMaxLSystemLength`, doc on `generateTreeMeshData`)
- Modify: `Shape/TreeGenerator.cpp:14-30` (cap), `:184` and `:250-266` (ring stack)
- Create: `tests/test_generator.cpp`; register `test_generator` in `CMakeLists.txt` (sources: test + `Shape/TreeGenerator.cpp`)

**Interfaces:**
- Produces: `inline TreeParams makeVariantParams(int iteration, int variant)` in `BenchParams.h` (body identical to the current one); `constexpr size_t kMaxLSystemLength = 64u << 20;` in `TreeMeshData.h`; `generateTreeMeshData` returns an empty `TreeMeshData` when expansion would exceed the cap.

- [ ] **Step 1: Write the failing tests** in `tests/test_generator.cpp` (functions called from `main` in this order: branch, geometry, valid, cap; using `CHECK`)

```cpp
void test_branch_before_first_forward() {   // "[X]F", X -> "+X", 1 iteration
  TreeParams p; p.axiom = "[X]F"; p.rules['X'] = "+X"; p.iteration = 1;
  TreeMeshData m = generateTreeMeshData(p);
  CHECK(m.trunk.vertices.size() == 26);     // fresh base ring + next ring
  CHECK(m.trunk.indices.size() == 72);      // 12 segments * 6
  for (unsigned i : m.trunk.indices) CHECK(i < 26);
}
void test_expansion_cap() {                 // 10^12 chars without the cap
  TreeParams p; p.rules['X'] = "XXXXXXXXXX"; p.iteration = 12;
  CHECK(generateTreeMeshData(p).totalVertices() == 0);
}
void test_benchmark_geometry_unchanged() {  // values from results/bench1_io_verified.csv
  CHECK(generateTreeMeshData(makeVariantParams(5, 0)).totalVertices() == 21555);
  CHECK(generateTreeMeshData(makeVariantParams(5, 0)).totalTriangles() == 35146);
  CHECK(generateTreeMeshData(makeVariantParams(6, 0)).totalVertices() == 86345);
  CHECK(generateTreeMeshData(makeVariantParams(6, 0)).totalTriangles() == 140646);
  CHECK(generateTreeMeshData(makeVariantParams(7, 19)).totalVertices() == 347047);
  CHECK(generateTreeMeshData(makeVariantParams(7, 19)).totalTriangles() == 564122);
}
void test_mesh_valid() {  // iter in {5,6}, v in {0,7,19}; every buffer of trunk/leaves/flowers:
  // indices.size() % 3 == 0, every index < vertices.size(), all position/normal/color components finite
}
```

- [ ] **Step 2: Run and confirm failure**

Run: `cmake --build build-release -j 8 --target test_generator && ./build-release/test_generator; echo "exit=$?"`
Expected: crash (`exit=139`, SIGSEGV) in `test_branch_before_first_forward`

- [ ] **Step 3: Implement**

- Ring stack stores the ring *and* whether it was valid: push `{currentRing, hasCurrentRing}` on `[`, restore both on `]`. An `F` after `]` with no saved ring then builds a fresh base ring.
- `expandGrammar` stops as soon as the next string would exceed `kMaxLSystemLength`; `generateTreeMeshData` then returns an empty `TreeMeshData`.
- `benchmark1.cpp` includes `BenchParams.h` and drops its local copy.

- [ ] **Step 4: Verify** (Release and ASan)

Run: `cmake --build build-release -j 8 && ctest --test-dir build-release --output-on-failure && cmake --build build-asan -j 8 && ctest --test-dir build-asan --output-on-failure`
Expected: `100% tests passed out of 3` twice, no sanitizer report

- [ ] **Step 5: Commit**: `git add include Shape src tests CMakeLists.txt && git commit -m "fix(generator): restore ring validity on ']' and cap L-system expansion"`

---

### Task 4: Validate `.tmesh` headers against the file size

**Files:**
- Modify: `Shape/TreeBinaryIO.cpp:89-92` (`readHeader`)
- Test: `tests/test_mesh_io.cpp`

**Interfaces:**
- Consumes: nothing new. Produces: no API change; every entry point (`inspectTreeMeshHeader`, `preallocateTreeMeshBuffers`, `readTreeMeshPreallocated`, `loadTreeMeshBinary[Timed]`) returns `false` for an invalid header.

- [ ] **Step 1: Write the failing tests** (helper `writeHeader(path, counts[6], extraBytes)` writes the 56-byte header with magic/version 1 and `extraBytes` zero bytes after it)

```cpp
void test_huge_counts_rejected() {          // trunkVertCount = 1ull << 40, nothing else
  TreeMeshData d; size_t mem; double ms;
  CHECK(!loadTreeMeshBinary(path, d, false));
  CHECK(!inspectTreeMeshHeader(path, mem));
  CHECK(!preallocateTreeMeshBuffers(path, d, ms));
}
void test_overflowing_counts_rejected() {   // trunkVertCount = UINT64_MAX / 36 + 1
  TreeMeshData d; CHECK(!loadTreeMeshBinary(path, d, false));
}
void test_trailing_bytes_rejected() {       // valid saved mesh + 1 appended byte
  TreeMeshData d; CHECK(!loadTreeMeshBinary(path, d, false));
}
```

- [ ] **Step 2: Run and confirm failure**

Run: `cmake --build build-release -j 8 --target test_mesh_io && ./build-release/test_mesh_io; echo "exit=$?"`
Expected: `exit=137` (killed during the 2^40 allocation)

- [ ] **Step 3: Implement**

In `readHeader`, after the magic/version check: `fstat(fd)`; compute `56 + 36*(vert counts) + 4*(index counts)` with `__builtin_mul_overflow`/`__builtin_add_overflow`; return `false` on overflow or if it differs from `st_size`.

- [ ] **Step 4: Verify**: `ctest --test-dir build-release --output-on-failure && cmake --build build-asan -j 8 && ctest --test-dir build-asan --output-on-failure` → all pass, no sanitizer report

- [ ] **Step 5: Commit**: `git commit -am "fix(io): reject headers that do not match the file size"`

---

### Task 5: Prefetcher: fix `reset()`, expose ready memory

**Files:**
- Modify: `include/AssetStreamer.h:84` (`mutex_` → `mutable`), add declarations
- Modify: `Shape/AssetStreamer.cpp:118-125`, add definitions
- Test: `tests/test_streamer.cpp`

**Interfaces:**
- Produces: `std::vector<std::pair<std::string, std::shared_ptr<const TreeMeshData>>> BackgroundPrefetcher::drainReady();` (moves out everything in `ready_`); `size_t BackgroundPrefetcher::readyBytes() const;` (sum of `memoryBytes()` in `ready_`).

- [ ] **Step 1: Write the failing tests** (meshes from `makeVariantParams(7, i)` saved to `/tmp/ptt_pf_<i>.tmesh`)

```cpp
void test_reset_with_queued_items() {       // enqueue k0..k5, reset() on std::async
  auto fut = std::async(std::launch::async, [&] { pf.reset(); });
  CHECK(fut.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
  CHECK(pf.completedCount() == 0);
  for (int i = 0; i < 6; ++i) CHECK(pf.takeReady("k" + std::to_string(i)) == nullptr);
}
void test_drain_ready() {                   // enqueue "a","b"; poll completedCount()==2 (≤5 s)
  CHECK(pf.readyBytes() == ma.memoryBytes() + mb.memoryBytes());
  auto items = pf.drainReady();
  CHECK(items.size() == 2);                 // keys {"a","b"}, contents == ma / mb
  CHECK(pf.readyBytes() == 0);
  CHECK(pf.drainReady().empty());
}
```

On a `wait_for` timeout the test prints the failure and calls `_exit(1)` (the deadlocked thread cannot be joined).

- [ ] **Step 2: Run and confirm failure**: `./build-release/test_streamer; echo "exit=$?"` → `CHECK failed: fut.wait_for(...)`, `exit=1`

- [ ] **Step 3: Implement**: in `reset()`, erase every queued request's key from `pendingOrActive_` before `queue_.clear()`; add `drainReady`/`readyBytes` (both lock `mutex_`).

- [ ] **Step 4: Verify**: `ctest` in `build-release` and `build-asan` → all pass

- [ ] **Step 5: Commit**: `git commit -am "fix(streamer): reset() no longer deadlocks; add drainReady/readyBytes"`

---

### Task 6: Page-cache residency helper

**Files:**
- Create: `include/PageCache.h`, `Shape/PageCache.cpp`, `tests/test_pagecache.cpp`
- Modify: `CMakeLists.txt` (add `Shape/PageCache.cpp` to `benchmark1`, `benchmark2`; new test `test_pagecache`)

**Interfaces:**
- Produces: `double residentFraction(const std::vector<std::string> &paths);` → byte-weighted fraction in `[0, 1]` of pages resident (via `mmap` + `mincore`, `MINCORE_INCORE`), or `-1.0` if any file cannot be opened or mapped. `constexpr double kColdResidencyMax = 0.05;`

- [ ] **Step 1: Write the tests**

```cpp
void test_cached_file_is_resident() {       // write 8 MiB via std::ofstream, read it back fully
  CHECK(residentFraction({path}) >= 0.9);
}
void test_uncached_copy_is_not_resident() { // copy with F_NOCACHE on both fds, 16 KiB-aligned
  CHECK(residentFraction({dst}) <= 0.05);   // 1 MiB buffer (posix_memalign), then fsync
}
void test_missing_file() { CHECK(residentFraction({"/nonexistent/x"}) == -1.0); }
```

- [ ] **Step 2: Run and confirm failure**: build fails (`residentFraction` undeclared)
- [ ] **Step 3: Implement** `Shape/PageCache.cpp`
- [ ] **Step 4: Verify**: `ctest --test-dir build-release --output-on-failure` → `100% tests passed out of 4`
- [ ] **Step 5: Commit**: `git add include/PageCache.h Shape/PageCache.cpp tests/test_pagecache.cpp CMakeLists.txt && git commit -m "feat: page-cache residency helper"`

---

### Task 7: Benchmark 1: real no-cache modes, cold verification, GPU timing

**Files:**
- Modify: `src/benchmark1.cpp` (modes `:104-106`, rest block `:139-149`, GPU `:172-176`, CSV `:230-237`)

**Interfaces:**
- Consumes: `residentFraction`, `kColdResidencyMax` (Task 6); `makeVariantParams` (Task 3).
- Produces: modes `nocache_read` (preallocate, then `readTreeMeshPreallocated(noCache=true)`) and `nocache_total` (`loadTreeMeshBinaryTimed(noCache=true)`). `rest` no longer measures no-cache. New last CSV column `cold_verified` = `1` if every timed `cold_*`/`nocache_*` read in the row had `residentFraction({path}) <= kColdResidencyMax` just before it, else `0` (empty when the mode does no cold reads).

- [ ] **Step 1: Implement** the modes and residency check. For GPU upload, time only construction plus `glFinish()`: hold the `Tree` in a `std::unique_ptr` declared outside the timed lambda and reset it after.
- [ ] **Step 2: Verify the GPU timing change does not break the run**: `./build-release/benchmark1 --mode rest --variants 2 --runs 2 --out /tmp/b1.csv` → exit 0, `gpu_upload_ms_mean` populated
- [ ] **Step 3: Verify modes exist**: `./build-release/benchmark1 --skip-save --mode nocache_total --variants 2 --runs 1 --out /tmp/b1n.csv` → exit 0, `nocache_total_load_ms_mean` populated
- [ ] **Step 4: Verify geometry columns unchanged**: `diff <(cut -d, -f1-6 results/bench1_io_verified.csv | head -3) <(cut -d, -f1-6 /tmp/b1.csv | head -3)` → no output
- [ ] **Step 5: Cached data must be flagged**: `./build-release/benchmark1 --skip-save --mode cold_read --variants 2 --runs 1 --out /tmp/b1c.csv && cut -d, -f22 /tmp/b1c.csv` (files are cached from Step 2) → every data row `0`
- [ ] **Step 6: Commit**: `git commit -am "bench1: purged no-cache modes, cold_verified column, GPU timing excludes teardown"`

---

### Task 8: Benchmark 2: one memory budget, cold guard, honest failures

**Files:**
- Modify: `src/benchmark2.cpp` (`acquireAsset` `:124-146`, frame loop `:179-203`, budget `:248`, CSV `:254-256`, config loop `:283-320`)

**Interfaces:**
- Consumes: `drainReady`, `readyBytes` (Task 5); `residentFraction`, `kColdResidencyMax` (Task 6).
- Produces: flags `--budget-frac <float>` (default `0.25`) and `--allow-cached-cold`. CSV: `peak_cache_mb_mean` → `peak_mem_mb_mean`; new columns `budget_mb`, `cold_verified`. Exit codes: `1` = asset failed to load, `3` = cold run requested on cached data.

- [ ] **Step 1: Implement**
  - At the start of every frame: `for (auto &[k, m] : prefetcher.drainReady()) cache.put(k, m);`
  - At the end of every frame: peak = max(peak, `cache.currentBytes() + prefetcher.readyBytes()`).
  - `cacheBudget = totalBytes * budgetFrac`; the banner prints the real percentage.
  - Run all `noCache` configs before any warm config (stable partition), so `warmDataset` can never precede a cold row.
  - Before the first cold config: `r = residentFraction(all dataset paths)`. If `r > kColdResidencyMax` and no `--allow-cached-cold`, print `dataset is <r*100>% cached; run sudo purge first` and exit 3. With the flag, write `cold_verified=0`.
  - If `acquireAsset` returns `nullptr`, print `failed to load <path>` and exit 1.
- [ ] **Step 2: On-demand rows stay within budget**: `./build-release/benchmark2 --only warm --runs 1 --out /tmp/b2w.csv` → for `on_demand` rows `peak_mem_mb_mean <= budget_mb`
- [ ] **Step 3: Equal-memory control works**: `./build-release/benchmark2 --only warm --runs 1 --budget-frac 0.70 --out /tmp/b2w70.csv` → banner shows `70%`
- [ ] **Step 4: Cached cold run is refused**: `./build-release/benchmark2 --only cold --out /tmp/b2c.csv; echo "exit=$?"` (dataset cached by Step 2) → `exit=3`
- [ ] **Step 5: Corrupt asset is fatal**: `mkdir -p /tmp/b2bad && cp bench_data/*.tmesh /tmp/b2bad/ && truncate -s 1000 /tmp/b2bad/large_v0.tmesh && ./build-release/benchmark2 --data-dir /tmp/b2bad --only warm --runs 1 --out /tmp/x.csv; echo "exit=$?"` → `exit=1` (caught at startup by header inspection, which Task 4 makes size-checked; the `acquireAsset` null guard covers files that vanish or fail mid-run)
- [ ] **Step 6: Commit**: `git commit -am "bench2: prefetch shares the cache budget, cold guard, fail on load errors"`

---

### Task 9: Runner script, provenance, results archive, README

**Files:**
- Modify: `run_io_benchmarks.sh`
- Create: `results/pre-fix/README.md`; `git mv` all 13 existing `results/*.csv` into `results/pre-fix/`
- Modify: `Readme.md`

**Interfaces:**
- Consumes: every flag, mode and column from Tasks 2, 7 and 8.
- Produces: `results/bench1_io_verified.csv`, `results/bench2_io_cold.csv`, `results/bench2_io_warm.csv`, `results/bench2_warm_equal_mem.csv`, `results/run_info.txt`.

- [ ] **Step 1: Rewrite the script** (keep `set -euo pipefail`)
  1. Build: `cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release && cmake --build build-release -j 8`; use `build-release/` binaries throughout.
  2. If `bench_data/` lacks the 60 files: `benchmark1 --mode rest --runs 1 --out results/tmp_runs/seed.csv` (without `--skip-save`).
  3. 5 purged trials each of `cold_read`, `cold_total`, `nocache_read`, `nocache_total` (`sudo purge` before each process), then `rest`.
  4. Merge as today, plus `nocache_read_ms_mean/std` and `nocache_total_load_ms_mean` from the purged trials; `cold_verified` = min over trials.
  5. `sudo purge` → `benchmark2 --only cold`, then `--only warm`, then the equal-memory control: `--only warm --budget-frac F` where `F = max(peak_mem_mb_mean over prefetch rows) / (budget_mb / 0.25)` read from the warm CSV.
  6. Write `results/run_info.txt`: date, `git rev-parse HEAD`, dirty file count, `sysctl -n machdep.cpu.brand_string hw.memsize`, `sw_vers -productVersion`, `clang++ --version | head -1`, build type.
  7. Exit 1 with a message if any `cold_verified` value in the outputs is `0`.
- [ ] **Step 2: Archive the old CSVs**. `results/pre-fix/README.md` says:
  - which machine-independent problems each file has: the `nocache_*` columns are warm in every bench1 file; cold ≈ warm in `bench2_results.csv`, `bench2_5ms.csv`, `bench2_16ms.csv`, `bench2_purged.csv`; `peak_cache_mb` excludes prefetch memory in every bench2 file;
  - that `bench1_io_verified.csv` `cold_*` and `bench2_io_cold_purged_v2.csv` were genuinely cold on the author's hardware.
- [ ] **Step 3: README**
  - Features: replace "Camera Control" with "auto-rotating view"; replace "Select from predefined L-System rules" with "edit the F and X rules"; replace "Lighting and shadowing" with "diffuse lighting".
  - Add a *Benchmarks* section: Release build is required; the script needs `sudo` for `purge`; what each output CSV and column means; generate-vs-load results depend on the SSD, so quote them together with `run_info.txt`.
- [ ] **Step 4: Verify the script's syntax**: `bash -n run_io_benchmarks.sh` → no output
- [ ] **Step 5: Commit**: `git add -A run_io_benchmarks.sh results Readme.md && git commit -m "bench: self-building runner with provenance; archive pre-fix results; correct README"`

---

### Task 10: Full verification run (needs the user for `sudo`)

- [ ] **Step 1: Run all tests**: `ctest --test-dir build-release --output-on-failure && ctest --test-dir build-asan --output-on-failure` → 4/4 pass in both
- [ ] **Step 2: The user runs, in their own Terminal**: `cd ~/Desktop/Procedural_Tree_Test && ./run_io_benchmarks.sh` → exits 0
- [ ] **Step 3: Check acceptance**
  - every `cold_verified` = `1`;
  - large tier: `nocache_read_ms_mean >= 2 × warm_read_ms_mean`;
  - every `on_demand` row: cold `wait_ms_mean` > warm `wait_ms_mean`;
  - `bench2_warm_equal_mem.csv` exists;
  - geometry columns match `results/pre-fix/bench1_io_verified.csv`.
- [ ] **Step 4: Compare and report**: new vs `results/pre-fix/` numbers, per tier (generate vs cold load vs warm load) and per Bench 2 strategy at equal memory; state which original conclusions held.
- [ ] **Step 5: Commit**: `git add results && git commit -m "results: verified re-run with provenance"`
