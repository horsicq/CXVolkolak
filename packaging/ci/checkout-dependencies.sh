#!/usr/bin/env bash
set -euo pipefail

script_dir=$(cd -- "$(dirname -- "$0")" && pwd)
workspace=${1:?Pass the directory that will contain the sibling checkouts}
mkdir -p -- "$workspace"
cd -- "$workspace"

while read -r repo commit; do
    case "$repo" in ''|\#*) continue ;; esac
    if [[ ! "$repo" =~ ^[A-Za-z0-9][A-Za-z0-9-]*$ || ! "$commit" =~ ^[0-9a-f]{40}$ ]]; then
        printf 'Invalid dependency entry for %s\n' "$repo" >&2
        exit 1
    fi
    mkdir -- "$repo"
    git -C "$repo" init --quiet
    git -C "$repo" config core.autocrlf false
    git -C "$repo" remote add origin "https://github.com/horsicq/$repo.git"
    git -C "$repo" fetch --no-tags --depth=1 origin "$commit"
    git -C "$repo" checkout --quiet --detach "$commit"
    git -C "$repo" submodule update --init --recursive --depth=1
    patch="$script_dir/patches/$repo.patch"
    if [[ -f "$patch" ]]; then
        git -C "$repo" apply --whitespace=nowarn "$patch"
    fi
done < "$script_dir/dependencies.txt"
