#!/usr/bin/env bash
# Produce a source tarball and a checksummed PKGBUILD for the committed tree.
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
out="$(realpath -m -- "${1:-$root/dist/source}")"
ref="${2:-HEAD}"
# Resolve once to an immutable commit. Do not mix working-tree edits with it.
commit="$(git -C "$root" rev-parse --verify --end-of-options "$ref^{commit}")"
version="$(git -C "$root" show "$commit:CMakeLists.txt" | "$root/scripts/project-version.sh" -)"
mkdir -p -- "$out"
filename="macromate-$version-source.tar.gz"
tmp="$(mktemp -d "$out/.source.XXXXXXXX")"
trap 'rm -rf -- "$tmp"' EXIT

git -C "$root" archive --format=tar --prefix="macromate-$version/" "$commit" | gzip -n > "$tmp/$filename"
sha="$(sha256sum "$tmp/$filename")"
sha="${sha%% *}"
git -C "$root" show "$commit:packaging/arch/PKGBUILD.in" |
    sed -e "s/@VERSION@/$version/g" -e "s/@SOURCE_SHA256@/$sha/g" > "$tmp/PKGBUILD"
bash -n "$tmp/PKGBUILD"
if grep -Eq '@[A-Z_]+@' "$tmp/PKGBUILD"; then
    echo "Unresolved PKGBUILD placeholders" >&2
    exit 1
fi
printf '%s\n' "$commit" > "$tmp/SOURCE_COMMIT"
for file in "$filename" PKGBUILD SOURCE_COMMIT; do
    mv -- "$tmp/$file" "$out/$file"
done
printf 'Source and PKGBUILD for %s (%s) written to %s\n' "$version" "$commit" "$out"
