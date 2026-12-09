# Procedural Tree Generation and Asset Streaming Benchmarks

A C++/OpenGL project that grows 3D trees from L-systems, plus two benchmarks
that ask when it is cheaper to **regenerate** a tree than to **load** it from
disk, and how much **prefetching** helps when streaming trees while a camera
moves through a world.

![Procedural Tree Demo](assets/Procedural_Tree.gif)

**Requirements:** macOS (Apple Silicon or Intel), an internet connection for
the one-time setup, about 1 GB of free disk space, and an administrator
password for the cold-SSD measurements.

---

## Quick start (3 commands)

Open **Terminal**, go to this folder, and run:

```bash
./setup.sh            # one time: installs the compiler tools and libraries
./run_benchmarks.sh   # builds, runs the unit tests, runs both benchmarks
cat results/summary.txt
```

- `setup.sh` checks/installs the Xcode Command Line Tools, Homebrew, `cmake`,
  `glfw`, `glm`, and downloads Dear ImGui. It skips anything already installed.
- `run_benchmarks.sh` takes about 5 minutes on an Apple M5 (longer on older
  Macs). It asks for your password
  **once**, because it runs `sudo purge` (which empties the macOS file cache)
  before every cold measurement. Nothing else runs with `sudo`.
- If you see `permission denied`, run `chmod +x *.sh` once, or prefix the
  command with `bash` (e.g. `bash setup.sh`).

### Options

| Command | What it does |
|---|---|
| `./run_benchmarks.sh --quick` | Fewer variants and repetitions (about 1–2 minutes). Good for a first check. |
| `./run_benchmarks.sh --no-cold` | Skips cold-SSD measurements, so no password is needed. Cold columns stay empty. |
| `./run_benchmarks.sh --skip-build` | Reuses the existing build instead of compiling again. |

---

## Compiling it yourself

`./build.sh` compiles an optimized (Release, `-O3`) build into `build-release/`
and runs the unit tests (`--clean` rebuilds from scratch, `--no-tests` skips
the tests). The same thing by hand:

```bash
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release -j
(cd build-release && ctest --output-on-failure)
```

This produces:

| Program | Purpose |
|---|---|
| `build-release/mvk_flower` | Interactive tree viewer (needs `vendor/imgui`, fetched by `setup.sh`) |
| `build-release/benchmark1` | Benchmark 1: generate vs. load |
| `build-release/benchmark2` | Benchmark 2: on-demand vs. prefetch streaming |
| `build-release/test_*` | Unit tests (run by `ctest`) |

The benchmarks refuse to run from an unoptimized build: at `-O0` tree
generation is about 35× slower, which would distort every comparison.

### Running the benchmarks by hand

The script is the recommended way, because cold measurements need a cache
purge before **each** trial. To run pieces yourself (from the project folder):

```bash
# Create the 60 test meshes (bench_data/, ~500 MB) and measure warm loads:
build-release/benchmark1 --mode rest --out /tmp/b1.csv

# One cold trial (must follow a purge, or it is flagged cold_verified=0):
sudo purge && build-release/benchmark1 --skip-save --mode cold_total --runs 1 --out /tmp/b1_cold.csv

# Benchmark 2: one cold run of one configuration (purge before every cold run):
build-release/benchmark2 --only cold --list-configs
sudo purge && build-release/benchmark2 --only cold --config grid_walk/neighbor_4 --runs 1 --out /tmp/b2_cold.csv

# Benchmark 2, all warm configurations:
build-release/benchmark2 --only warm --out /tmp/b2_warm.csv
```

| `benchmark1` option | Meaning |
|---|---|
| `--mode M` | `cold_read`, `cold_total`, `nocache_read`, `nocache_total`, `rest` (generation, warm loads, GPU upload) or `all` (quick smoke test; cold columns will not be cold) |
| `--variants N` / `--runs N` | Trees per size tier (default 20) / repetitions per tree (default 5) |
| `--skip-save` | Use existing files in `--data-dir` (default `bench_data`) instead of writing them |

| `benchmark2` option | Meaning |
|---|---|
| `--only cold\|warm` | Run only the cold (F_NOCACHE, after purge) or warm (page cache) configurations |
| `--config M/m`, `--list-configs` | Run one configuration, e.g. `random/prefetch`; list the names |
| `--budget-frac F` | Memory budget as a fraction of the dataset (default 0.25) |
| `--runs N`, `--visits N`, `--frame-work-ms N` | Repetitions (5), camera moves per run (30), simulated frame work (10 ms) |
| `--allow-cached-cold` | Run cold runs even if data is cached (rows marked `cold_verified=0`) instead of refusing |

---

## What the benchmarks measure

**Trees.** Three size tiers, 20 trees each, from the same L-system at depth
5, 6 and 7: about 1.2 MB, 4.8 MB and 19 MB per tree on disk.

**Benchmark 1: generate vs. load.** For every tree it measures:
generating the mesh on the CPU; loading it from a **cold** SSD (file cache
emptied with `sudo purge` first); loading it from the **warm** page cache; a
pure read with `F_NOCACHE` right after a purge; and uploading it to the GPU.

**Benchmark 2: streaming.** A camera visits 20 regions (3 trees each) with a
memory budget of 25 % of the dataset (LRU cache), moving sequentially,
randomly, or on a 5×4 grid. It compares loading on demand with prefetching
the next region (directional) or all 4 grid neighbours. Prefetched trees join
the LRU cache, and so its budget, at the start of the next frame; trees that
finish loading during a frame wait outside it until then, so prefetch rows can
peak somewhat above the budget. `peak_mem_mb` reports that true peak, and an
extra run gives on-demand loading the largest prefetch peak as its budget so
the two can be compared at equal memory. A frame costs 10 ms of simulated
work plus any time spent waiting for trees; frames over 33 ms count as stalls.

**How "cold" is verified.** macOS's `F_NOCACHE` does *not* skip data that is
already cached, and it still leaves much of a medium or large file in the cache
after reading it (the 56-byte file header makes the reads unaligned). So a
measurement is only cold if `sudo purge` emptied the cache right before it:
`run_benchmarks.sh` purges before every cold trial of Benchmark 1 and before
every cold simulation run of Benchmark 2. The programs then check with
`mincore()` that no file is more than 5 % cached, before each cold read
(Benchmark 1) or each cold simulation run (Benchmark 2). If one is, Benchmark 1
marks the row `cold_verified=0`, Benchmark 2 refuses to run, and
`run_benchmarks.sh` reports the failure instead of writing a misleading result.

One limit remains: *within* a single Benchmark 2 cold run, a tree that was
evicted and is loaded again can be partly served from what macOS kept after its
first read (up to about three quarters of a large file). Avoiding that
completely would need page-aligned data in the file, i.e. a file-format change.

## Output files (`results/`)

| File | Contents |
|---|---|
| `summary.txt` | Short table of the main numbers (printed at the end of the run) |
| `bench1_io_verified.csv` | One row per tree: size, generation time, cold/warm/no-cache load and read times (ms, mean and std), GPU upload, `cold_verified` |
| `bench2_io_cold.csv`, `bench2_io_warm.csv` | One row per movement × method: total wait, average and 95th-percentile frame time, stalls, `peak_mem_mb` (cache + prefetched), MB read, `budget_mb`, `cold_verified` |
| `bench2_warm_equal_mem.csv` | Warm run with the budget raised to the largest prefetch peak. Compare its `on_demand` rows with the prefetch rows of `bench2_io_warm.csv` to separate the benefit of prefetching from the benefit of extra memory (its own prefetch rows overshoot again and are not used) |
| `run_info.txt` | Machine, SSD, macOS, compiler and git commit of the run |
| `pre-fix/` | Results produced before the correctness fixes, with notes on their known problems |

Cold-load results depend heavily on the SSD, so always quote them together
with `run_info.txt`.

## Interactive viewer

```bash
build-release/mvk_flower
```

Sliders change the L-system depth, branch angle, length, reduction factor and
leaf/flower size; two text boxes edit the `F` and `X` rules. The tree is drawn
with brown cylinder branches, green leaves and red flowers under diffuse
lighting and rotates automatically. Press `Esc` to quit.

| ![Screenshot 1](assets/screenshot_1.png) | ![Screenshot 2](assets/screenshot_2.png) |
|---|---|
| ![Screenshot 3](assets/screenshot_3.png) | ![Screenshot 4](assets/screenshot_4.png) |

## Project layout

Each folder in `src/` is a small library with one job; headers sit next to
their `.cpp` files and are included as `"module/File.h"`.

| Path | Contents |
|---|---|
| `src/core/` | Mesh types, L-system expansion (`LSystem`), geometry pieces (`MeshBuilder`) and the 3D turtle that grows a tree (`TreeGenerator`). CPU only, no OpenGL |
| `src/io/` | `.tmesh` binary format: save, validated load, timed and no-cache reads (`MeshFile`); page-cache residency check with `mincore` (`PageCache`) |
| `src/streaming/` | Memory-bounded LRU cache (`AssetCache`) and background loading thread (`Prefetcher`) |
| `src/render/` | OpenGL buffers (`GpuMesh`), a tree on the GPU (`TreeModel`), shader program (`Shader`) |
| `src/app/` | Interactive viewer: window + ImGui setup, settings panel, shaders, `main.cpp` |
| `benchmarks/common/` | Helpers shared by both benchmarks: statistics, timer, the benchmark tree parameters |
| `benchmarks/bench1/` | Benchmark 1: options, measurements, CSV/console report, hidden OpenGL context |
| `benchmarks/bench2/` | Benchmark 2: options, the 14 configurations, dataset, camera path, simulation, report |
| `scripts/` | Python helpers used by `run_benchmarks.sh`: merge trial CSVs, equal-memory budget, summary |
| `tests/` | Unit tests (mesh validity, file format, cache, prefetcher, residency check) |
| `setup.sh`, `build.sh`, `run_benchmarks.sh` | Install, compile, run everything |

Dependencies only go one way: `io` uses `core`, `streaming` uses `io`, and
`render` uses `core`. The benchmarks and the viewer sit on top.

## Troubleshooting

| Message | Fix |
|---|---|
| `cmake not found` / CMake configuration failed | Run `./setup.sh`. |
| `Refusing to benchmark an unoptimized build` | Build with `./build.sh` (Release). |
| `Dataset is N% in the page cache` / `cold_verified=0` | Cold runs must directly follow `sudo purge`; use `./run_benchmarks.sh`, and close other apps reading many files. |
| `no OpenGL context; GPU upload times will be NaN` | Run from a logged-in desktop session (not over SSH). |
| `sudo is required` | Enter your password, or use `--no-cold`. |
