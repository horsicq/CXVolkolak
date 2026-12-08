#!/usr/bin/env bash
set -euo pipefail

script_dir=$(cd -- "$(dirname -- "$0")" && pwd)
project_dir=$(cd -- "$script_dir/../.." && pwd)

git -C "$project_dir" submodule sync --recursive
git -C "$project_dir" -c core.autocrlf=false submodule update --init --recursive --depth=1
