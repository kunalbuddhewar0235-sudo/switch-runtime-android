#!/data/data/com.termux/files/usr/bin/bash
set -euo pipefail

if ! command -v pkg >/dev/null 2>&1; then
  echo "This setup script is intended for Termux on Android."
  exit 1
fi

pkg update -y
pkg install -y git clang make pkg-config zlib unzip python

BUILD_DIR="$HOME/src/nstool-v1.9.2"
mkdir -p "$HOME/src"

if [ ! -d "$BUILD_DIR/.git" ]; then
  git clone --depth 1 --branch v1.9.2 --recurse-submodules \
    https://github.com/jakcron/nstool.git "$BUILD_DIR"
else
  git -C "$BUILD_DIR" submodule update --init --recursive
fi

cd "$BUILD_DIR"
make deps -j2
make -j2

test -x ./nstool
install -m 0755 ./nstool "$PREFIX/bin/nstool"

echo
echo "NSTool installed at: $PREFIX/bin/nstool"
nstool --help || true
