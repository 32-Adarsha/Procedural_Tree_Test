cmake_minimum_required(VERSION 3.16)

project(procedural_flower CXX)


set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON) 
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)


find_package(OpenGL REQUIRED)
find_package(glfw3 CONFIG REQUIRED)


add_executable(mvk_flower
    src/app_window.cpp 
    Shape/Draw.cpp
    Shape/Tree.cpp
    Shape/TreeGenerator.cpp
    Shape/TreeBinaryIO.cpp
    vendor/imgui/imgui.cpp
    vendor/imgui/imgui_demo.cpp
    vendor/imgui/imgui_draw.cpp
    vendor/imgui/imgui_tables.cpp
    vendor/imgui/imgui_widgets.cpp
    vendor/imgui/backends/imgui_impl_glfw.cpp
    vendor/imgui/backends/imgui_impl_opengl3.cpp
)

target_include_directories(mvk_flower PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/vendor/imgui
  ${CMAKE_CURRENT_SOURCE_DIR}/vendor/imgui/backends
)

target_link_libraries(mvk_flower PRIVATE
    OpenGL::GL
    glfw
)


set(HOMEBREW_PREFIX "/opt/homebrew")


set_target_properties(mvk_flower PROPERTIES
    BUILD_RPATH   "${HOMEBREW_PREFIX}/lib"
    INSTALL_RPATH "${HOMEBREW_PREFIX}/lib"
)

enable_testing()
add_executable(test_mesh_io
    tests/test_mesh_io.cpp
    Shape/TreeGenerator.cpp
    Shape/TreeBinaryIO.cpp
)
target_include_directories(test_mesh_io PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${HOMEBREW_PREFIX}/include
)
add_test(NAME test_mesh_io COMMAND test_mesh_io)

add_executable(test_streamer
    tests/test_streamer.cpp
    Shape/AssetStreamer.cpp
    Shape/TreeGenerator.cpp
    Shape/TreeBinaryIO.cpp
)
target_include_directories(test_streamer PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${HOMEBREW_PREFIX}/include
)
add_test(NAME test_streamer COMMAND test_streamer)

add_executable(benchmark1
    src/benchmark1.cpp
    Shape/Draw.cpp
    Shape/Tree.cpp
    Shape/TreeGenerator.cpp
    Shape/TreeBinaryIO.cpp
)
target_include_directories(benchmark1 PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${HOMEBREW_PREFIX}/include
)
target_link_libraries(benchmark1 PRIVATE
    OpenGL::GL
    glfw
)
set_target_properties(benchmark1 PROPERTIES
    BUILD_RPATH   "${HOMEBREW_PREFIX}/lib"
    INSTALL_RPATH "${HOMEBREW_PREFIX}/lib"
)

add_executable(benchmark2
    src/benchmark2.cpp
    Shape/AssetStreamer.cpp
    Shape/TreeGenerator.cpp
    Shape/TreeBinaryIO.cpp
)
target_include_directories(benchmark2 PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${HOMEBREW_PREFIX}/include
)
