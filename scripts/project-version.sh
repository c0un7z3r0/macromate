#!/usr/bin/env bash
# Print the single release version defined by the root CMake project.
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
file="${1:-$root/CMakeLists.txt}"
if [[ "$file" == "-" ]]; then
    version="$(sed -nE 's/^[[:space:]]*project\(MacroMate[[:space:]]+VERSION[[:space:]]+([0-9]+\.[0-9]+\.[0-9]+)([[:space:]]|\)).*/\1/p')"
else
    version="$(sed -nE 's/^[[:space:]]*project\(MacroMate[[:space:]]+VERSION[[:space:]]+([0-9]+\.[0-9]+\.[0-9]+)([[:space:]]|\)).*/\1/p' "$file")"
fi
if [[ ! "$version" =~ ^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$ ]]; then
    printf 'Cannot find a unique stable MacroMate version in %s\n' "$file" >&2
    exit 1
fi
printf '%s\n' "$version"
