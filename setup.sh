#!/usr/bin/env bash
# Installs everything needed to build this project on macOS:
#   Xcode Command Line Tools (compiler), Homebrew, cmake, glfw, glm,
#   and the Dear ImGui sources (vendor/imgui) for the interactive app.
# Safe to run more than once: anything already installed is skipped.
set -euo pipefail
cd "$(dirname "$0")"

IMGUI_COMMIT=0ff810038dae8da18be7556bef69c75b485b5196
BREW_PACKAGES=(cmake glfw glm)

step() { printf '\n==> %s\n' "$*"; }
die() { printf '\nERROR: %s\n' "$*" >&2; exit 1; }

[[ "$(uname -s)" == "Darwin" ]] || die "This project only runs on macOS (it uses F_NOCACHE, purge and mincore)."

step "Checking Xcode Command Line Tools (C++ compiler)"
if ! xcode-select -p >/dev/null 2>&1; then
  xcode-select --install || true
  die "A window opened to install the Command Line Tools. Finish it, then run ./setup.sh again."
fi
command -v clang++ >/dev/null || die "clang++ not found even though Command Line Tools are installed."
echo "ok: $(clang++ --version | head -1)"

step "Checking Homebrew"
for prefix in /opt/homebrew /usr/local; do
  if [[ -x "$prefix/bin/brew" ]] && ! command -v brew >/dev/null; then
    eval "$("$prefix/bin/brew" shellenv)"
  fi
done
if ! command -v brew >/dev/null; then
  echo "Homebrew (https://brew.sh) is needed to install cmake, glfw and glm."
  read -r -p "Install Homebrew now? It will ask for your password. [y/N] " answer
  [[ "$answer" =~ ^[Yy]$ ]] || die "Homebrew is required. Install it from https://brew.sh and run ./setup.sh again."
  /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
  for prefix in /opt/homebrew /usr/local; do
    [[ -x "$prefix/bin/brew" ]] && eval "$("$prefix/bin/brew" shellenv)"
  done
  command -v brew >/dev/null || die "Homebrew installed but not on PATH. Open a new terminal and run ./setup.sh again."
fi
echo "ok: $(brew --version | head -1) at $(brew --prefix)"

step "Installing build dependencies: ${BREW_PACKAGES[*]}"
for pkg in "${BREW_PACKAGES[@]}"; do
  if brew list --versions "$pkg" >/dev/null 2>&1; then
    echo "ok: $(brew list --versions "$pkg")"
  else
    brew install "$pkg"
  fi
done

step "Fetching Dear ImGui (needed only for the interactive app)"
if [[ -f vendor/imgui/imgui.cpp ]]; then
  echo "ok: vendor/imgui already present"
else
  fetched=0
  if [[ -d .git ]] && command -v git >/dev/null; then
    git submodule update --init vendor/imgui && fetched=1 || true
  fi
  if [[ $fetched -eq 0 ]]; then
    # Not a git checkout (e.g. a zip): download the pinned commit directly.
    rm -rf vendor/imgui && mkdir -p vendor/imgui
    curl -fsSL "https://github.com/ocornut/imgui/archive/${IMGUI_COMMIT}.tar.gz" |
      tar -xz -C vendor/imgui --strip-components=1
  fi
  [[ -f vendor/imgui/imgui.cpp ]] || die "Could not fetch Dear ImGui into vendor/imgui."
  echo "ok: vendor/imgui at ${IMGUI_COMMIT:0:7}"
fi

step "Checking python3 (used to merge benchmark results)"
command -v python3 >/dev/null || die "python3 not found (it ships with the Command Line Tools)."
echo "ok: $(python3 --version)"

printf '\nSetup complete. Next:\n  ./build.sh            compile + run unit tests\n  ./run_benchmarks.sh   compile, test and run both benchmarks\n'
