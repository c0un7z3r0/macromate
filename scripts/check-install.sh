#!/usr/bin/env bash
# Check an installed or extracted package without touching USB hardware.
set -euo pipefail

fail() {
    printf 'Install check failed: %s\n' "$*" >&2
    exit 1
}
require_file() {
    [[ -f "$1" && -s "$1" ]] || fail "missing or empty file: $1"
}
require_absent() {
    [[ ! -e "$1" && ! -L "$1" ]] || fail "unexpected path: $1"
}

if [[ $# != 5 ]]; then
    echo "Usage: $0 PREFIX VERSION full|cli|tui DOCS:ON|OFF NATIVE_RULES:ON|OFF" >&2
    exit 2
fi
prefix="${1%/}"
version="$2"
profile="$3"
docs="$4"
native="$5"
case "$profile" in full|cli|tui) ;; *) fail "invalid profile: $profile";; esac
for option in "$docs" "$native"; do
    [[ "$option" == ON || "$option" == OFF ]] || fail "invalid option: $option"
done
if [[ "$native" == ON ]]; then
    command -v cmp >/dev/null ||
        fail "missing verification tool: cmp (install diffutils)"
fi

printf 'Checking MacroMate %s (%s) at %s\n' "$version" "$profile" "$prefix"
# CPack portable archives use bin/ and share/ under their top-level directory.
for app in cli tui; do
    program="$prefix/bin/macromate-$app"
    if [[ "$profile" == full || "$profile" == "$app" ]]; then
        [[ -f "$program" && -x "$program" ]] || fail "missing or non-executable program: $program"
        if ! reported="$("$program" --version)"; then
            fail "$program --version failed"
        fi
        [[ "$reported" == "MacroMate $version" ]] ||
            fail "$program reported '$reported', expected 'MacroMate $version'"
        "$program" --help >/dev/null || fail "$program --help failed"
    else
        require_absent "$program"
    fi
done

doc="$prefix/share/doc/macromate"
for file in README.md CHANGELOG.md LICENSE THIRD_PARTY_NOTICES.txt docs/config-bindings.md docs/releasing.md; do
    require_file "$doc/$file"
done
data_rule="$prefix/share/macromate/udev/70-macromate.rules"
native_rule="$prefix/lib/udev/rules.d/70-macromate.rules"
require_file "$data_rule"
if [[ "$docs" == ON ]]; then
    require_file "$doc/api/index.html"
else
    require_absent "$doc/api"
fi
if [[ "$native" == ON ]]; then
    require_file "$native_rule"
    if cmp -- "$data_rule" "$native_rule"; then
        :
    else
        cmp_status=$?
        if [[ "$cmp_status" == 1 ]]; then
            fail "udev rule differs from packaged rule: $native_rule"
        fi
        fail "cannot compare udev rules (cmp exit $cmp_status): $data_rule and $native_rule"
    fi
    require_file "$prefix/share/licenses/macromate/LICENSE"
    require_file "$doc/copyright"
else
    require_absent "$native_rule"
fi
# Internal libraries, tests and development files must not ship.
# The installation prefix can be a live /usr with unrelated system files.
for path in "$prefix"/lib/libmacromate* "$prefix"/lib64/libmacromate* \
    "$prefix"/include/macromate* "$prefix"/bin/macromate_*_tests; do
    require_absent "$path"
done
if [[ "$prefix" != /usr ]]; then
    # In a private staged/extracted prefix no unrelated development files
    # should exist, including multiarch library directories.
    forbidden="$(find "$prefix" -type f \( -name '*.a' -o -name '*.hpp' -o -name '*.h' \
        -o -name 'macromate_*_tests' -o -name '*.debug' \) -print -quit)"
    [[ -z "$forbidden" ]] || fail "unexpected development/test file: $forbidden"
fi
printf 'Verified MacroMate %s (%s) at %s\n' "$version" "$profile" "$prefix"
