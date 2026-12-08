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

# CPU-only mesh generation, binary I/O and streaming (no OpenGL).
add_library(tree_core STATIC
    Shape/TreeGenerator.cpp
    Shape/TreeBinaryIO.cpp
    Shape/AssetStreamer.cpp
    Shape/PageCache.cpp
)
target_include_directories(tree_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tree_core PUBLIC glm::glm-header-only Threads::Threads)

# OpenGL mesh upload and drawing.
add_library(tree_render STATIC
    Shape/Draw.cpp
    Shape/Tree.cpp
)
target_link_libraries(tree_render PUBLIC tree_core OpenGL::GL glfw)

# Interactive app: needs the Dear ImGui sources in vendor/imgui (./setup.sh).
set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/vendor/imgui)
if(EXISTS ${IMGUI_DIR}/imgui.cpp)
  add_executable(mvk_flower
      src/app_window.cpp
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

add_executable(benchmark1 src/benchmark1.cpp)
target_link_libraries(benchmark1 PRIVATE tree_render)

add_executable(benchmark2 src/benchmark2.cpp)
target_link_libraries(benchmark2 PRIVATE tree_core)

enable_testing()
foreach(t test_mesh_io test_streamer test_generator test_pagecache)
  add_executable(${t} tests/${t}.cpp)
  target_link_libraries(${t} PRIVATE tree_core)
  add_test(NAME ${t} COMMAND ${t})
endforeach()
