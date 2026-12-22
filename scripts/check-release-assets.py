#!/usr/bin/env python3
"""Verify the exact release file set and the source archive checksum."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys


def main():
    if len(sys.argv) != 4:
        raise SystemExit("Usage: check-release-assets.py DIRECTORY VERSION COMMIT")
    folder, version, commit = Path(sys.argv[1]), sys.argv[2], sys.argv[3]
    if not re.fullmatch(r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)", version):
        raise SystemExit("Invalid release version")
    if not re.fullmatch(r"(?:[0-9a-f]{40}|[0-9a-f]{64})", commit):
        raise SystemExit("Invalid source commit")

    root = Path(__file__).resolve().parent.parent
    targets = json.loads((root / "packaging/targets.json").read_text())
    source = f"macromate-{version}-source.tar.gz"
    formats = [job["format"] for job in targets["build"]] + ["ARCH"]
    expected = {source, "PKGBUILD", "SRCINFO", "SOURCE_COMMIT"}
    for kind in formats:
        name = subprocess.check_output(
            [root / "scripts/package-name.sh", kind, version], text=True
        ).strip()
        if name in expected:
            raise SystemExit(f"Duplicate expected package: {name}")
        expected.add(name)

    actual = {p.name for p in folder.iterdir()}
    if expected != actual:
        raise SystemExit(f"Missing: {sorted(expected - actual)}; unexpected: {sorted(actual - expected)}")
    for name in sorted(expected):
        path = folder / name
        if not path.is_file() or path.is_symlink() or path.stat().st_size == 0:
            raise SystemExit(f"Invalid release asset: {name}")
    if (folder / "SOURCE_COMMIT").read_text().strip() != commit:
        raise SystemExit("Source commit mismatch")
    with (folder / source).open("rb") as stream:
        checksum = hashlib.file_digest(stream, "sha256").hexdigest()
    recipe = (folder / "PKGBUILD").read_text()
    if not re.search(rf"^pkgver={re.escape(version)}$", recipe, re.M):
        raise SystemExit("PKGBUILD version mismatch")
    if not re.search(rf"^sha256sums=\('{checksum}'\)$", recipe, re.M):
        raise SystemExit("PKGBUILD source checksum mismatch")
    srcinfo = (folder / "SRCINFO").read_text()
    url = f"{source}::https://github.com/c0un7z3r0/macromate/releases/download/v{version}/{source}"
    for field, value in (("pkgbase", "macromate"), ("pkgname", "macromate"),
                         ("pkgver", version), ("pkgrel", "1"), ("arch", "x86_64"),
                         ("sha256sums", checksum), ("source", url)):
        if not re.search(rf"^\s*{field} = {re.escape(value)}$", srcinfo, re.M):
            raise SystemExit(f"SRCINFO {field} mismatch")
    print(f"Verified {len(expected)} release assets for {version} ({commit})")


if __name__ == "__main__":
    main()
