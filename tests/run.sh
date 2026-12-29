#!/usr/bin/env bash
# Exercise the scheduler math in isolation; no Wayland session or hardware needed.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
git apply --include='src/output/Jit*.hpp' "$root/jit.patch"
for test in "$root"/tests/*.cpp; do
    "${CXX:-c++}" -std=c++23 -Wall -Wextra -Werror -Isrc/output "$test" -o test
    ./test
done
