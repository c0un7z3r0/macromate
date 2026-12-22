#!/usr/bin/env bash
# Extract a nonempty, exact version section from CHANGELOG.md.
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
version="${1:-$("$root/scripts/project-version.sh")}"
awk -v version="$version" '
    $0 == "## [" version "]" || index($0, "## [" version "] - ") == 1 {
        found = 1; next
    }
    found && /^## / { exit }
    found && /^\[[0-9]+\.[0-9]+\.[0-9]+\]:/ { exit }
    found { if ($0 ~ /[^[:space:]]/) content = 1; print }
    END { if (!found || !content) exit 1 }
' "$root/CHANGELOG.md"
