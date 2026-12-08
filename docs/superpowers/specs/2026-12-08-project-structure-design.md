# Project restructure: simpler, decoupled code in module folders

## Intent

The code works but reads as over-engineered and tangled. The owner wants it
to read like a capable graduate student wrote it (possibly with AI help):
plain, well-organized code where each file has one job and the folder layout
shows how the parts depend on each other.

## Goals

- Split the code into module folders (core, io, streaming, render, app,
  benchmarks, scripts, tests) with a clear one-way dependency direction.
- Break the long benchmark `main()` functions into small named functions
  across a few files (options, measurement, output).
- Remove dead code: `Line`, `Cylinder`, `ShapeFactory`, the unused triangle
  VAO in the viewer.
- Move the four Python programs out of `run_benchmarks.sh` into `scripts/`.
- Plain comments; no `===== Section =====` banners.
- Update the README's project layout table.

## Non-goals / anti-goals

- No behaviour change: program names (`mvk_flower`, `benchmark1`,
  `benchmark2`, `test_*`), command-line options, CSV columns and console
  output stay the same, so `run_benchmarks.sh`, README and `results/` stay
  valid.
- Generated geometry must not change (`test_generator` checks vertex and
  triangle counts against the recorded results).
- Do not remove the correctness machinery (cold-cache checks, `F_NOCACHE`,
  header validation, expansion caps); reorganize and simplify its code only.
- No deliberately sloppy code or fake mistakes.

## Approaches

1. **Module folders with headers next to sources (chosen).** `src/<module>/`
   holds `.h` and `.cpp` together; each module is a small CMake library.
   Easy to navigate, makes dependencies visible.
2. Keep `include/` + `src/` split, only rename files. Less churn, but does not
   decouple anything.
3. Full rewrite. Risks changing results; rejected.

## Layout

```
src/core/        Mesh.h (Vertex, MeshBuffers, TreeMeshData), TreeParams.h,
                 LSystem.h/.cpp, MeshBuilder.h/.cpp, TreeGenerator.h/.cpp
src/io/          MeshFile.h/.cpp (.tmesh save/load), PageCache.h/.cpp
src/streaming/   AssetCache.h/.cpp, Prefetcher.h/.cpp
src/render/      GpuMesh.h/.cpp, TreeModel.h/.cpp, Shader.h/.cpp
src/app/         main.cpp, Window.h/.cpp?, SettingsPanel.h/.cpp
benchmarks/common/  Stats.h, Timer.h, VariantParams.h, BuildCheck.h
benchmarks/bench1/  main.cpp, Options.h/.cpp, Measure.h/.cpp, Report.h/.cpp
benchmarks/bench2/  main.cpp, Options.h/.cpp, Configs.h/.cpp, Dataset.h/.cpp,
                    Movement.h/.cpp, Simulation.h/.cpp
scripts/         merge_bench1.py, merge_bench2_cold.py, equal_mem_budget.py,
                 summarize.py
tests/           unchanged tests, updated includes
```

Dependencies: core <- io <- streaming; core <- render; app -> render;
bench1 -> io + render; bench2 -> streaming.

## Left to the builder

Exact file split within a module, naming of internal helpers, and wording of
comments, as long as the goals above hold.
