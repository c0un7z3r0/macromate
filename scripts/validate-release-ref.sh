#!/usr/bin/env bash
# Check the stable version, annotated tag and checked-out commit together.
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
[[ $# == 1 ]] || exit 2
version="$("$root/scripts/project-version.sh")"
ref="$1"
[[ "$ref" == "refs/tags/v$version" ]] || { echo "Tag does not match v$version" >&2; exit 1; }
[[ "$(git -C "$root" cat-file -t "$ref")" == tag ]] || { echo "An annotated tag is required" >&2; exit 1; }
[[ "$(git -C "$root" rev-parse "$ref^{commit}")" == "$(git -C "$root" rev-parse HEAD)" ]] || {
    echo "Tag does not point to the checked-out commit" >&2; exit 1;
}
