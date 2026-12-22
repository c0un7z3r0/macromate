#!/usr/bin/env bash
# Build, test and stage-install a MacroMate profile, locally or in CI.
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
if [[ $# -lt 3 || $# -gt 4 ]]; then
    echo "Usage: $0 BUILD_DIR Debug|Release full|cli|tui [CXX_COMPILER]" >&2
    exit 2
fi
build_dir="$(realpath -m -- "$1")"
build_type="$2"
profile="$3"
compiler="${4:-${CXX:-g++}}"
case "$build_type" in Debug|Release) ;; *) echo "Invalid build type: $build_type" >&2; exit 2;; esac
case "$profile" in
    full) cli=ON; tui=ON; tests=ON; docs=OFF ;;
    cli)  cli=ON; tui=OFF; tests=OFF; docs=OFF ;;
    tui)  cli=OFF; tui=ON; tests=OFF; docs=OFF ;;
    *) echo "Invalid build profile: $profile" >&2; exit 2 ;;
esac
tests="${MACROMATE_BUILD_TESTS:-$tests}"
docs="${MACROMATE_BUILD_DOCS:-$docs}"
sanitizers="${MACROMATE_ENABLE_SANITIZERS:-OFF}"
jobs="${MACROMATE_BUILD_JOBS:-2}"
if [[ ! "$jobs" =~ ^[1-9][0-9]*$ ]]; then
    echo "MACROMATE_BUILD_JOBS must be a positive integer" >&2
    exit 2
fi
for option in "$tests" "$docs" "$sanitizers" "${MACROMATE_INSTALL_NATIVE_RULES:-OFF}"; do
    if [[ "$option" != ON && "$option" != OFF ]]; then
        echo "Build options must be ON or OFF" >&2
        exit 2
    fi
done
# This script intentionally uses a static build for fetched dependencies.
cmake -S "$root" -B "$build_dir" -G Ninja \
    -DCMAKE_CXX_COMPILER="$compiler" -DCMAKE_BUILD_TYPE="$build_type" \
    -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_DOCDIR=share/doc/macromate \
    -DBUILD_SHARED_LIBS=OFF \
    -DMACROMATE_BUILD_CLI="$cli" -DMACROMATE_BUILD_TUI="$tui" \
    -DMACROMATE_BUILD_TESTS="$tests" -DMACROMATE_BUILD_DOCS="$docs" \
    -DMACROMATE_INSTALL_NATIVE_RULES="${MACROMATE_INSTALL_NATIVE_RULES:-OFF}" \
    -DMACROMATE_ENABLE_SANITIZERS="$sanitizers"
cmake --build "$build_dir" --parallel "$jobs"
if [[ "$tests" == ON ]]; then
    ctest --test-dir "$build_dir" --output-on-failure --no-tests=error
fi

# Check the actual installed executables, not the build-tree copies.
stage="$(mktemp -d)"
trap 'rm -rf -- "$stage"' EXIT
DESTDIR="$stage" cmake --install "$build_dir"
version="$("$root/scripts/project-version.sh")"
"$root/scripts/check-install.sh" "$stage/usr" "$version" "$profile" "$docs" \
    "${MACROMATE_INSTALL_NATIVE_RULES:-OFF}"
