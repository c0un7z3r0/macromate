#!/usr/bin/env bash
# Check an installed or extracted package without touching USB hardware.
set -euo pipefail

if [[ $# != 5 ]]; then
    echo "Usage: $0 PREFIX VERSION full|cli|tui DOCS:ON|OFF NATIVE_RULES:ON|OFF" >&2
    exit 2
fi
prefix="${1%/}"
version="$2"
profile="$3"
docs="$4"
native="$5"
case "$profile" in full|cli|tui) ;; *) echo "Invalid profile" >&2; exit 2;; esac
for option in "$docs" "$native"; do
    [[ "$option" == ON || "$option" == OFF ]] || exit 2
done
# CPack portable archives use bin/ and share/ under their top-level directory.
for app in cli tui; do
    program="$prefix/bin/macromate-$app"
    if [[ "$profile" == full || "$profile" == "$app" ]]; then
        test -x "$program"
        test "$("$program" --version)" = "MacroMate $version"
        "$program" --help >/dev/null
    else
        test ! -e "$program"
    fi
done
doc="$prefix/share/doc/macromate"
for file in README.md CHANGELOG.md LICENSE THIRD_PARTY_NOTICES.txt docs/config-bindings.md docs/releasing.md; do
    test -s "$doc/$file"
done
test -s "$prefix/share/macromate/udev/70-macromate.rules"
if [[ "$docs" == ON ]]; then
    test -s "$doc/api/index.html"
else
    test ! -e "$doc/api"
fi
if [[ "$native" == ON ]]; then
    test -s "$prefix/lib/udev/rules.d/70-macromate.rules"
    cmp "$prefix/share/macromate/udev/70-macromate.rules" "$prefix/lib/udev/rules.d/70-macromate.rules"
    test -s "$prefix/share/licenses/macromate/LICENSE"
    test -s "$doc/copyright"
else
    test ! -e "$prefix/lib/udev/rules.d/70-macromate.rules"
fi
# Internal libraries, tests and development files must not ship.
# The installation prefix can be a live /usr with unrelated system files.
for path in "$prefix"/lib/libmacromate* "$prefix"/lib64/libmacromate* \
    "$prefix"/include/macromate* "$prefix"/bin/macromate_*_tests; do
    test ! -e "$path"
done
if [[ "$prefix" != /usr ]]; then
    # In a private staged/extracted prefix no unrelated development files
    # should exist, including multiarch library directories.
    forbidden="$(find "$prefix" -type f \( -name '*.a' -o -name '*.hpp' -o -name '*.h' \
        -o -name 'macromate_*_tests' -o -name '*.debug' \) -print -quit)"
    if [[ -n "$forbidden" ]]; then
        echo "Unexpected development/test file: $forbidden" >&2
        exit 1
    fi
fi
printf 'Verified MacroMate %s (%s) at %s\n' "$version" "$profile" "$prefix"
