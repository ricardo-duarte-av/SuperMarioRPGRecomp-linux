#!/usr/bin/env bash
# Build the Linux AppImage on a clean Ubuntu 22.04 host (GitHub Actions or a
# local `podman run ubuntu:22.04`). Ubuntu 22.04 is deliberately old: an
# AppImage only runs on systems whose glibc is at least as new as the build
# host's, and linuxdeploy's bundled strip/patchelf corrupt libraries built
# with the newer RELR relocations used by current Fedora/Arch.
#
# Inputs (environment):
#   SMRPG_ROM       path to the verified ROM (default: ./smrpg.sfc). It is
#                   only used to generate src/gen/*.c and is never packaged.
#   VERSION         version stamp (default: dev)
#   SKIP_APT=1      skip apt dependency install (deps already present)
#
# Output: release-linux/SuperMarioRPGSNESRecomp-linux-$VERSION-x86_64.AppImage
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

SDL3_TAG="release-3.2.20"
VERSION="${VERSION:-dev}"
SMRPG_ROM="${SMRPG_ROM:-$ROOT/smrpg.sfc}"
SUDO=""; [ "$(id -u)" = 0 ] || SUDO="sudo"

if [ "${SKIP_APT:-0}" != 1 ]; then
  echo "::group::apt dependencies"
  export DEBIAN_FRONTEND=noninteractive
  $SUDO apt-get update -q
  $SUDO apt-get install -y -q --no-install-recommends \
    build-essential cmake ninja-build git curl ca-certificates file \
    python3 python3-tomli imagemagick pkg-config patch \
    libgl1-mesa-dev libegl1-mesa-dev libgles2-mesa-dev \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev \
    libxss-dev libxinerama-dev libxfixes-dev libxtst-dev libxkbcommon-dev \
    libwayland-dev wayland-protocols libdecor-0-dev \
    libasound2-dev libpulse-dev libpipewire-0.3-dev \
    libdbus-1-dev libudev-dev libibus-1.0-dev libdrm-dev libgbm-dev \
    libfuse2 desktop-file-utils
  echo "::endgroup::"
fi

# The engine needs CMake >= 3.24; Ubuntu 22.04 ships 3.22.
if ! cmake -P /dev/stdin <<<'if(CMAKE_VERSION VERSION_LESS 3.24)
  message(FATAL_ERROR old)
endif()' >/dev/null 2>&1; then
  echo "::group::install CMake 3.31"
  command -v pip3 >/dev/null 2>&1 || $SUDO apt-get install -y -q --no-install-recommends python3-pip
  $SUDO python3 -m pip install -q "cmake==3.31.6"
  hash -r
  cmake --version | head -1
  echo "::endgroup::"
fi

# SDL3 is not packaged for Ubuntu 22.04; build a pinned release into /usr/local
# so build_linux.sh's cmake-dir probe finds it and linuxdeploy bundles it.
if [ ! -f /usr/local/lib/cmake/SDL3/SDL3Config.cmake ]; then
  echo "::group::build SDL3 ($SDL3_TAG)"
  SDL_SRC="$(mktemp -d)"
  git clone --depth 1 --branch "$SDL3_TAG" https://github.com/libsdl-org/SDL.git "$SDL_SRC"
  cmake -S "$SDL_SRC" -B "$SDL_SRC/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr/local -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TESTS=OFF
  cmake --build "$SDL_SRC/build"
  $SUDO cmake --install "$SDL_SRC/build"
  $SUDO ldconfig
  rm -rf "$SDL_SRC"
  echo "::endgroup::"
fi

# Rust toolchain for the recompiler's native analyzer (version pinned by
# snesrecomp/recompiler-rs/rust-toolchain.toml; rustup installs it on demand).
export PATH="$HOME/.cargo/bin:$PATH"
if ! command -v rustup >/dev/null 2>&1; then
  echo "::group::install rustup"
  curl -sSf https://sh.rustup.rs | sh -s -- -y --profile minimal --default-toolchain none
  echo "::endgroup::"
fi

git config --global --add safe.directory '*' 2>/dev/null || true
if [ ! -f snesrecomp/runner/runner.cmake ] || [ ! -f recomp-ui/recomp_ui.cmake ]; then
  git submodule update --init --recursive
fi

# Local fixes to the pinned submodules (see tools/patches/README.md).
for sub in snesrecomp recomp-ui; do
  for p in tools/patches/"$sub"-*.patch; do
    [ -f "$p" ] || continue
    if git -C "$sub" apply --reverse --check "$ROOT/$p" 2>/dev/null; then
      echo "patch already applied: $p"
    else
      echo "applying $p"
      git -C "$sub" apply "$ROOT/$p"
    fi
  done
done

# Stage the ROM for regeneration only. regen verifies its SHA-256.
[ -f "$SMRPG_ROM" ] || { echo "ERROR: ROM not found at $SMRPG_ROM" >&2; exit 1; }
if [ "$(readlink -f "$SMRPG_ROM")" != "$ROOT/smrpg.sfc" ]; then
  cp "$SMRPG_ROM" "$ROOT/smrpg.sfc"
fi

echo "::group::regenerate C from ROM"
bash tools/regen.sh --no-tests
echo "::endgroup::"

echo "::group::build + package AppImage"
SNESRECOMP_SDL_BACKEND=SDL3 bash tools/build-linux.sh \
  --version "$VERSION" --jobs "$(nproc)" --build "$ROOT/build-ci"
echo "::endgroup::"

# Safety net: the ROM must never end up inside the AppImage.
APP="$ROOT/release-linux/SuperMarioRPGSNESRecomp-linux-$VERSION-x86_64.AppImage"
CHECK="$(mktemp -d)"
( cd "$CHECK" && "$APP" --appimage-extract >/dev/null )
{
  if find "$CHECK/squashfs-root" -type f \( -iname '*.sfc' -o -iname '*.smc' \) | grep -q .; then
    echo "ERROR: a ROM file was packaged into the AppImage" >&2; exit 1
  fi
  ROM_SHA="$(sha256sum smrpg.sfc | cut -d' ' -f1)"
  if find "$CHECK/squashfs-root" -type f -size 4096k -exec sha256sum {} + | grep -q "$ROM_SHA"; then
    echo "ERROR: ROM bytes found inside the AppImage" >&2; exit 1
  fi
}
rm -rf "$CHECK"
echo "OK: $APP"
