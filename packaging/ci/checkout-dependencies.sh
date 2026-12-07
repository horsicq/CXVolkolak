#!/usr/bin/env bash
set -euo pipefail

script_dir=$(cd -- "$(dirname -- "$0")" && pwd)
project_dir=$(cd -- "$script_dir/../.." && pwd)

git -C "$project_dir" submodule sync --recursive
git -C "$project_dir" -c core.autocrlf=false submodule update --init --recursive --depth=1

for patch in "$script_dir"/patches/*.patch; do
    [[ -f "$patch" ]] || continue
    repo=${patch##*/}
    repo="$project_dir/dep/${repo%.patch}"
    if git -C "$repo" apply --reverse --check --whitespace=nowarn "$patch" 2>/dev/null; then
        continue
    fi
    git -C "$repo" apply --whitespace=nowarn "$patch"
done
