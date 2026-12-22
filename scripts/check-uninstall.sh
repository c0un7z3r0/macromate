#!/usr/bin/env bash
# Run only after native package removal in a clean verification container.
set -euo pipefail
prefix="${1:-/usr}"
for path in bin/macromate-cli bin/macromate-tui \
    lib/udev/rules.d/70-macromate.rules share/macromate/udev/70-macromate.rules \
    share/doc/macromate/README.md share/licenses/macromate/LICENSE; do
    if [[ -e "$prefix/$path" ]]; then
        echo "Package removal left $prefix/$path" >&2
        exit 1
    fi
done
