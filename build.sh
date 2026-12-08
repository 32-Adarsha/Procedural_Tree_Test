#!/usr/bin/env bash
# Compiles the project (optimized Release build) into build-release/ and runs
# the unit tests. Used by run_benchmarks.sh; can also be run on its own.
#
# Usage: ./build.sh [--clean] [--no-tests]
#   --clean     delete build-release/ first (full rebuild)
#   --no-tests  compile only, skip the unit tests
set -euo pipefail
cd "$(dirname "$0")"

BUILD_DIR=build-release
CLEAN=0
RUN_TESTS=1
for arg in "$@"; do
  case "$arg" in
    --clean) CLEAN=1 ;;
    --no-tests) RUN_TESTS=0 ;;
    -h|--help) sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "Unknown option: $arg (see ./build.sh --help)" >&2; exit 1 ;;
  esac
done

die() { printf '\nERROR: %s\n' "$*" >&2; exit 1; }

# Homebrew may not be on PATH in a fresh terminal.
if ! command -v brew >/dev/null; then
  for prefix in /opt/homebrew /usr/local; do
    if [[ -x "$prefix/bin/brew" ]]; then eval "$("$prefix/bin/brew" shellenv)"; fi
  done
fi
command -v cmake >/dev/null || die "cmake not found. Run ./setup.sh first."
command -v clang++ >/dev/null || die "C++ compiler not found. Run ./setup.sh first."

PREFIX_ARGS=()
if command -v brew >/dev/null; then
  PREFIX_ARGS=(-DCMAKE_PREFIX_PATH="$(brew --prefix)")
fi

if [[ $CLEAN -eq 1 ]]; then
  rm -rf "$BUILD_DIR"
fi

echo "==> Configuring ($BUILD_DIR, Release)"
cmake -S . -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release ${PREFIX_ARGS[@]+"${PREFIX_ARGS[@]}"} >/dev/null ||
  die "CMake configuration failed (missing glfw/glm? run ./setup.sh)."

echo "==> Compiling"
cmake --build "$BUILD_DIR" -j "$(sysctl -n hw.ncpu)"

if [[ $RUN_TESTS -eq 1 ]]; then
  echo "==> Running unit tests"
  (cd "$BUILD_DIR" && ctest --output-on-failure)
fi

echo
echo "Build complete. Programs in $BUILD_DIR/:"
for exe in benchmark1 benchmark2 mvk_flower; do
  if [[ -x "$BUILD_DIR/$exe" ]]; then echo "  $BUILD_DIR/$exe"; fi
done
