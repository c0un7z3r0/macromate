#!/usr/bin/env bash
# Build exactly one package format in the matching Linux distribution.
# Never installs the package on the host. Native install checks run in CI containers.
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
if [[ $# -lt 4 || $# -gt 5 ]]; then
    echo "Usage: $0 DEB|RPM|TGZ TARGET BUILD_DIR OUTPUT_DIR [CXX_COMPILER]" >&2
    exit 2
fi
generator="$1"
target="$2"
build="$(realpath -m -- "$3")"
output="$(realpath -m -- "$4")"
compiler="${5:-${CXX:-g++}}"
[[ "$(uname -m)" == x86_64 ]] || { echo "Only x86_64 release packages are supported" >&2; exit 2; }
[[ "$target" =~ ^[a-z0-9][a-z0-9.-]*$ ]] || { echo "Invalid target label" >&2; exit 2; }
tools=(cpack)
case "$generator" in
    DEB) native=ON; tools+=(dpkg-deb dpkg-shlibdeps file) ;;
    RPM) native=ON; tools+=(rpmbuild) ;;
    TGZ) native=OFF; tools+=(tar) ;;
    *) echo "Invalid package format: $generator" >&2; exit 2 ;;
esac
# Detect missing packaging tools before compiling or running CTest.
for tool in "${tools[@]}"; do
    if ! command -v "$tool" >/dev/null; then
        printf 'Missing required %s packaging tool: %s\n' "$generator" "$tool" >&2
        exit 1
    fi
done
version="$("$root/scripts/project-version.sh")"
export MACROMATE_BUILD_TESTS=ON MACROMATE_BUILD_DOCS=OFF MACROMATE_ENABLE_SANITIZERS=OFF
export MACROMATE_INSTALL_NATIVE_RULES="$native"
"$root/scripts/build.sh" "$build" Release full "$compiler"

stage="$(mktemp -d)"
trap 'rm -rf -- "$stage"' EXIT
mkdir -p "$stage/packages" "$stage/extracted" "$output"
cpack --config "$build/CPackConfig.cmake" -G "$generator" -B "$stage/packages"
name="$("$root/scripts/package-name.sh" "$generator" "$version")"
package="$stage/packages/$name"
test -s "$package"
case "$generator" in
    DEB)
        test "$(dpkg-deb -f "$package" Package)" = macromate
        test "$(dpkg-deb -f "$package" Architecture)" = amd64
        test "$(dpkg-deb -f "$package" Version)" = "$version-1"
        dpkg-deb -f "$package" Depends | grep -q 'libhidapi-hidraw0'
        dpkg-deb -x "$package" "$stage/extracted"
        prefix="$stage/extracted/usr"
        ;;
    RPM)
        test "$(rpm -qp --qf '%{NAME}' "$package")" = macromate
        test "$(rpm -qp --qf '%{ARCH}' "$package")" = x86_64
        test "$(rpm -qp --qf '%{VERSION}-%{RELEASE}' "$package")" = "$version-1"
        rpm -qp --requires "$package" | grep -q 'libhidapi-hidraw'
        (cd "$stage/extracted" && rpm2cpio "$package" | cpio -idm --quiet)
        prefix="$stage/extracted/usr"
        ;;
    TGZ)
        tar -xzf "$package" -C "$stage/extracted"
        prefix="$stage/extracted/${name%.tar.gz}"
        ;;
esac
"$root/scripts/check-install.sh" "$prefix" "$version" full OFF "$native"
install -m 0644 "$package" "$output/$name"
printf 'Package: %s\n' "$output/$name"
