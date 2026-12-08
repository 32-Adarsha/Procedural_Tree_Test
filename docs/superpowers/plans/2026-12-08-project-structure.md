# Project Restructure Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Reorganize the code into module folders with small, single-purpose files, without changing any program output.

**Architecture:** One CMake library per module under `src/` (core, io, streaming, render), headers next to sources, included as `"module/File.h"` from `src/`. Benchmarks live in `benchmarks/` with a shared header-only `common/`. Python helpers leave `run_benchmarks.sh` for `scripts/`.

**Tech Stack:** C++17, CMake, OpenGL 3.3 / GLFW / glm / Dear ImGui, POSIX I/O on macOS, Python 3 (stdlib only).

**Spec:** `docs/superpowers/specs/2026-12-08-project-structure-design.md`

## Global Constraints

- Program names stay `mvk_flower`, `benchmark1`, `benchmark2`, `test_mesh_io`, `test_streamer`, `test_generator`, `test_pagecache`; built into `build-release/` by `./build.sh`.
- Command-line options, CSV headers/columns, the `Cold check:` line and exit codes (1 error, 2 unoptimized, 3 cached cold) stay the same.
- Generated meshes must be byte-identical: keep every constant (12 segments, `3.14159f` in rings, `3.14159265f` in flowers, colours, `0.707f` radius shrink, RNG call order, `glm::rotate`-based rotation, per-command normalization).
- Generation must not get faster or slower on purpose (it is a measured quantity): keep the ring-as-index-vector representation and the `reserve` in the expansion loop.
- Timed regions in both benchmarks cover exactly what they cover today.
- No `===== Section =====` comment banners. Plain comments that explain why.

## Review Focus

1. `benchmark2 --regions N` with N not a multiple of 5 segfaults today (grid neighbour outside the region list): reject it with an error, exit 1. Checked in Task 6.
2. A `.tmesh` whose header counts overflow or do not match the file size must still be rejected before allocating (`test_mesh_io` keeps these cases).
3. Rule text typed in the viewer that explodes (`X -> XXXXXXXXXX`, depth 8) must give an empty tree, not hang: covered by the generator caps and `test_generator`.
4. Prefetched meshes must still be counted in `peak_mem_mb`: `on_demand` rows' `peak_mem_mb_mean` / `bytes_requested_mb_mean` must equal the baseline exactly (they are deterministic).
5. The summary/merge Python must produce byte-identical output to the old heredocs on the same inputs.

## Equivalence check (used by every task)

Baseline recorded in `$SCRATCH/baseline` from the old build (`SCRATCH=/private/tmp/claude-501/s/566230767168/scratchpad`):
mesh hashes (`hashes.txt`, 15 files), `b1.csv` (cols 1-6), `b2.csv` (on_demand cols 12-13), `configs*.txt`, error messages/exit codes.
`$SCRATCH/compare.sh` rebuilds, reruns the same commands into `$SCRATCH/after`, and diffs them. Expected output ends with `ALL EQUIVALENT`.

---

### Task 1: core module

**Files:**
- Create: `src/core/Mesh.h` (Vertex, MeshBuffers, TreeMeshData), `src/core/TreeParams.h`, `src/core/LSystem.h/.cpp`, `src/core/MeshBuilder.h/.cpp`, `src/core/TreeGenerator.h/.cpp`
- Modify: `CMakeLists.txt` (library `tree_core`, include dir `src`), `tests/test_generator.cpp`

**Interfaces (Produces):**
- `std::string expandLSystem(const std::string &axiom, const std::map<char, std::string> &rules, int iterations)` — `""` when over `kMaxLSystemLength` (64 Mi chars) or `kMaxDrawCommands` (1 Mi `F`/`X`).
- `struct Ring { std::vector<unsigned int> indices; };` `Ring addRing(MeshBuffers&, glm::vec3 pos, glm::vec3 dir, glm::vec3 up, float radius)`, `void connectRings(MeshBuffers&, const Ring&, const Ring&)`, `void addLeaf(MeshBuffers&, glm::vec3 pos, glm::vec3 dir, glm::vec3 up, float size)`, `void addFlower(MeshBuffers&, glm::vec3 pos, glm::vec3 dir, float radius)`.
- `TreeMeshData generateTreeMeshData(const TreeParams &params)` (name kept).
- Branch state: `struct Branch { Turtle turtle; std::optional<Ring> ring; }` on one stack (replaces the two parallel stacks).

- [ ] Step 1: write the files; rotation commands go in one helper `rotateTurtle(Turtle&, char, float angleRad)`.
- [ ] Step 2: build `tree_core` + `test_generator`; run `ctest -R test_generator` → PASS (geometry counts unchanged).

### Task 2: io module

**Files:** Create `src/io/MeshFile.h/.cpp`, `src/io/PageCache.h/.cpp`; Modify `tests/test_mesh_io.cpp`, `tests/test_pagecache.cpp`, `CMakeLists.txt` (`tree_io` links `tree_core`).

**Interfaces (Produces):**
- `bool saveMesh(const std::string &path, const TreeMeshData &mesh)`
- `bool loadMesh(const std::string &path, TreeMeshData &mesh, bool noCache = false)`
- `struct LoadTimes { double allocationMs = 0, readMs = 0, totalMs = 0; };` `bool loadMeshTimed(const std::string &path, TreeMeshData &mesh, bool noCache, LoadTimes &times)`
- `bool readMeshSize(const std::string &path, size_t &memoryBytes)` (header only)
- `bool allocateFromHeader(const std::string &path, TreeMeshData &mesh, double &allocationMs)`
- `bool readIntoAllocated(const std::string &path, TreeMeshData &mesh, bool noCache, double &readMs)`
- `double residentFraction(const std::vector<std::string> &paths)` (unchanged)

Header becomes `struct FileHeader { uint32_t magic, version; PartCounts parts[3]; }` with `PartCounts { uint64_t vertices, indices; }` — same 56-byte layout. Size check uses division (`count > remaining / elementSize`) instead of `__builtin_*_overflow`.

- [ ] Step 1: write the files, update tests to the new names.
- [ ] Step 2: `ctest -R "test_mesh_io|test_pagecache"` → PASS.

### Task 3: streaming module

**Files:** Create `src/streaming/AssetCache.h/.cpp`, `src/streaming/Prefetcher.h/.cpp`; Modify `tests/test_streamer.cpp`, `CMakeLists.txt` (`tree_streaming` links `tree_io`, Threads).

**Interfaces (Produces):** `using MeshPtr = std::shared_ptr<const TreeMeshData>;`
- `AssetCache(size_t maxBytes)`: `bool get(key, MeshPtr&)`, `void put(key, MeshPtr)`, `bool contains(key) const`, `currentBytes()`, `maxBytes()`, `entryCount()`, `evictions()`. (Unused `hits/misses/clear` removed.)
- `Prefetcher(bool noCache)`: `enqueue(key, path)`, `MeshPtr waitFor(key)`, `std::vector<std::pair<std::string, MeshPtr>> drainReady()`, `size_t readyBytes() const`, `reset()`, `bytesRequested()`, `completedCount()`. (`takeReady` removed; `waitFor` already returns a finished mesh immediately.)

- [ ] Step 1: write the files, update the test (`takeReady(k) == nullptr` → `waitFor(k) == nullptr`).
- [ ] Step 2: `ctest -R test_streamer` → PASS.

### Task 4: render module + viewer

**Files:** Create `src/render/GL.h` (the GLFW/GL include defines, once), `src/render/GpuMesh.h/.cpp`, `src/render/TreeModel.h/.cpp`, `src/render/Shader.h/.cpp`, `src/app/main.cpp`, `src/app/AppWindow.h/.cpp`, `src/app/SettingsPanel.h/.cpp`, `src/app/TreeShader.h` (GLSL as raw string literals). Delete `include/Draw.h`, `Shape/Draw.cpp`, `Shape/Tree.cpp`, `src/app_window.cpp`.

**Interfaces (Produces):**
- `class GpuMesh { explicit GpuMesh(const MeshBuffers&); void draw() const; }` non-copyable, deletes its buffers.
- `class TreeModel { explicit TreeModel(const TreeMeshData&); void draw() const; }` uploads trunk, leaves, flowers in that order.
- `class Shader { Shader(const char *vertexSrc, const char *fragmentSrc); void use() const; void setMat4(const char*, const glm::mat4&) const; void setVec3(const char*, glm::vec3) const; }`
- `struct TreeSettings { TreeParams params; char ruleF[128]; char ruleX[256]; }`, `bool drawSettingsPanel(TreeSettings&)` (true if changed).

Viewer keeps: 640×480 "Flower" window, slider labels/ranges, clear colour (0.2,0.3,0.3), Y rotation by time, light at (1,1,2), Esc quits. Dead code (`Line`, `Cylinder`, `ShapeFactory`, test triangle VAO) removed.

- [ ] Step 1: write the files; build `mvk_flower`.
- [ ] Step 2: run it for 3 s (`perl -e 'alarm 3; exec @ARGV' build-release/mvk_flower`; exit 142 = still running, not crashed).

### Task 5: benchmark common + benchmark 1

**Files:** Create `benchmarks/common/{Stats.h,Timer.h,VariantParams.h,BenchCommon.h}`, `benchmarks/bench1/{main.cpp,Options.h,Options.cpp,Measure.h,Measure.cpp,Report.h,Report.cpp}`. Delete `include/helper.h`, `include/BenchParams.h`, `src/benchmark1.cpp`. `bench_common` INTERFACE library (include dir `benchmarks`); tests that use `makeVariantParams` link it.

**Interfaces:** `BenchCommon.h`: `kOptimizedBuild`, `kUnoptimizedMessage`, `kColdResidencyMax = 0.05`, `void makeParentDir(const std::string &file)`. bench1: `struct Options` + `bool parseOptions(int, char**, Options&)`; `struct ModeFlags` from mode; `bool measureVariant(const TreeParams&, const std::string &path, const Options&, bool hasGL, VariantResult&)`; `class OffscreenContext`; `writeCsvHeader/writeCsvRow`, `TierSummary` (add + print).

- [ ] Step 1: write the files.
- [ ] Step 2: `compare.sh` → mesh hashes, `b1.csv` cols 1-6, bad-mode message and exit code equal.

### Task 6: benchmark 2

**Files:** Create `benchmarks/bench2/{main.cpp,Options.h/.cpp,Configs.h/.cpp,Dataset.h/.cpp,Movement.h/.cpp,Simulation.h/.cpp,Report.h/.cpp}`. Delete `src/benchmark2.cpp`.

**Interfaces:** `std::vector<BenchConfig> allConfigs()` (cold first, then warm, 7 strategies each, in today's order — no `stable_partition`); `bool loadDataset(dir, numRegions, Dataset&)`; `struct Grid { int cols = 5, rows; }`, `std::vector<int> neighbors(const Grid&, int)`, `int stepGridWalk(...)`, `std::vector<int> predictRegions(...)`; `RunMetrics runSimulation(const Dataset&, size_t budget, const BenchConfig&, const Options&)`. RNG seed 42 and its call order unchanged.

- [ ] Step 1: write the files; `--regions` must be a positive multiple of 5, else `--regions must be a positive multiple of 5 (the grid is 5 columns wide)` and exit 1.
- [ ] Step 2: `compare.sh` → configs lists, on_demand deterministic columns, cold refusal (exit 3), `--allow-cached-cold` row, bad config message equal; `--regions 2` exits 1 with the message.

### Task 7: Python helpers out of run_benchmarks.sh

**Files:** Create `scripts/merge_results.py` (subcommands `bench1 TMP TRIALS COLD OUT`, `bench2-cold TMP RUNS OUT CONFIG...`), `scripts/equal_memory_budget.py WARM_CSV`, `scripts/summarize.py OUT COLD`. Modify `run_benchmarks.sh` to call them with `python3 -I scripts/<name>.py ...`.

- [ ] Step 1: extract the four old heredocs from `git show HEAD:run_benchmarks.sh` into `$SCRATCH/oldpy/`.
- [ ] Step 2: generate merge inputs in `$SCRATCH/pytest/` with the new binaries (bench1 trials ×2 per cold mode + rest, bench2 cold ×2 per config with `--allow-cached-cold`).
- [ ] Step 3: run old vs new on the same inputs (and `summarize`/`equal_memory_budget` on the real `results/`); `diff` → no differences, same exit codes.
- [ ] Step 4: `bash -n run_benchmarks.sh` → OK.

### Task 8: clean-up and docs

**Files:** Delete now-empty `include/`, `Shape/`; Modify `Readme.md` (project layout table, troubleshooting unchanged), `make_zip.sh` untouched.

- [ ] Step 1: `./build.sh --clean` → all 4 tests pass; `compare.sh` → `ALL EQUIVALENT`.
- [ ] Step 2: `grep -rn "=====" src benchmarks tests` → nothing; no references to old paths (`grep -rn "Shape/\|include/\|helper.h\|BenchParams.h" CMakeLists.txt Readme.md *.sh src benchmarks tests`) → nothing.
- [ ] Step 3: report; commit only if the user asks.
