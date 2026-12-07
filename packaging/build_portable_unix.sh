#!/bin/sh
set -eu

project=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build=${1:-"${TMPDIR:-/tmp}/CXVolkolak-portable-$(uname -s)-$(uname -m)"}
cmake -S "$project" -B "$build" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build "$build" --config Release --parallel
cpack --config "$build/CPackConfig.cmake" -C Release -B "$build/release"
