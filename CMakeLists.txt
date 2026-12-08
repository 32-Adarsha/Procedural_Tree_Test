cmake_minimum_required(VERSION 3.16)

project(procedural_flower CXX)

# Benchmarks are meaningless without optimization (-O0 makes generation ~35x
# slower), so default to Release when no build type is given.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(OpenGL REQUIRED)
find_package(glfw3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(Threads REQUIRED)

# Libraries: one per folder in src/. Headers are included as "module/File.h".
# Dependencies: io uses core, streaming uses io, render uses core.

# L-system and tree mesh generation (CPU only).
add_library(tree_core STATIC
    src/core/LSystem.cpp
    src/core/MeshBuilder.cpp
    src/core/TreeGenerator.cpp
)
target_include_directories(tree_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(tree_core PUBLIC glm::glm-header-only)

# .tmesh files and the page-cache check.
add_library(tree_io STATIC
    src/io/MeshFile.cpp
    src/io/PageCache.cpp
)
target_link_libraries(tree_io PUBLIC tree_core)

# LRU cache and background prefetcher.
add_library(tree_streaming STATIC
    src/streaming/AssetCache.cpp
    src/streaming/Prefetcher.cpp
)
target_link_libraries(tree_streaming PUBLIC tree_io Threads::Threads)

# OpenGL upload and drawing.
add_library(tree_render STATIC
    src/render/GpuMesh.cpp
    src/render/TreeModel.cpp
    src/render/Shader.cpp
)
target_link_libraries(tree_render PUBLIC tree_core OpenGL::GL glfw)

# Header-only helpers shared by the benchmarks (and some tests).
add_library(bench_common INTERFACE)
target_include_directories(bench_common INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/benchmarks)
target_link_libraries(bench_common INTERFACE tree_core)

# Interactive viewer: needs the Dear ImGui sources in vendor/imgui (./setup.sh).
set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/vendor/imgui)
if(EXISTS ${IMGUI_DIR}/imgui.cpp)
  add_executable(mvk_flower
      src/app/main.cpp
      src/app/AppWindow.cpp
      src/app/SettingsPanel.cpp
      ${IMGUI_DIR}/imgui.cpp
      ${IMGUI_DIR}/imgui_demo.cpp
      ${IMGUI_DIR}/imgui_draw.cpp
      ${IMGUI_DIR}/imgui_tables.cpp
      ${IMGUI_DIR}/imgui_widgets.cpp
      ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
      ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
  )
  target_include_directories(mvk_flower PRIVATE ${IMGUI_DIR} ${IMGUI_DIR}/backends)
  target_link_libraries(mvk_flower PRIVATE tree_render)
else()
  message(WARNING "vendor/imgui is missing: skipping the interactive app "
                  "(mvk_flower). Run ./setup.sh to fetch it. Tests and "
                  "benchmarks are unaffected.")
endif()

# Benchmark 1: generate vs. load.
add_executable(benchmark1
    benchmarks/bench1/main.cpp
    benchmarks/bench1/Options.cpp
    benchmarks/bench1/Measure.cpp
    benchmarks/bench1/OffscreenContext.cpp
    benchmarks/bench1/Report.cpp
)
target_link_libraries(benchmark1 PRIVATE tree_io tree_render bench_common)

# Benchmark 2: on-demand vs. prefetch streaming.
add_executable(benchmark2
    benchmarks/bench2/main.cpp
    benchmarks/bench2/Options.cpp
    benchmarks/bench2/Configs.cpp
    benchmarks/bench2/Dataset.cpp
    benchmarks/bench2/CameraPath.cpp
    benchmarks/bench2/Simulation.cpp
    benchmarks/bench2/Report.cpp
)
target_link_libraries(benchmark2 PRIVATE tree_streaming bench_common)

# Unit tests (run with ctest).
enable_testing()

function(add_unit_test name)
  add_executable(${name} tests/${name}.cpp)
  target_link_libraries(${name} PRIVATE ${ARGN})
  add_test(NAME ${name} COMMAND ${name})
endfunction()

add_unit_test(test_mesh_io tree_io)
add_unit_test(test_streamer tree_streaming bench_common)
add_unit_test(test_generator bench_common)
add_unit_test(test_pagecache tree_io)

# benchmark2 must refuse a region count that does not fill its 5-wide grid
# (it used to crash with a grid neighbour outside the region list).
add_test(NAME benchmark2_rejects_bad_regions
         COMMAND benchmark2 --allow-unoptimized --regions 3)
set_tests_properties(benchmark2_rejects_bad_regions PROPERTIES
                     PASS_REGULAR_EXPRESSION "multiple of 5")
