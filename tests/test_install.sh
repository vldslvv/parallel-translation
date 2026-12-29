#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
prefix="$tmp/my tools"

# Reuse the executable just built by CMake.
make -o release install RELEASE_DIR="$1" PREFIX="$prefix" DESTDIR=
binary=$(find "$prefix" -type f -name parallel-translation)
"$binary" --help
touch "$prefix/keep"
make uninstall PREFIX="$prefix" DESTDIR=
test "$(find "$prefix" -type f)" = "$prefix/keep"
test -z "$(find "$prefix" -type d -name parallel-translation)"
