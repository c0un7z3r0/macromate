#!/usr/bin/env bash
# Canonical public filename for each binary package type.
set -euo pipefail
[[ $# == 2 && "$2" =~ ^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$ ]] || exit 2
case "$1" in
    DEB) printf 'macromate_%s-1_amd64.deb\n' "$2" ;;
    RPM) printf 'macromate-%s-1.x86_64.rpm\n' "$2" ;;
    TGZ) printf 'macromate-%s-linux-x86_64.tar.gz\n' "$2" ;;
    ARCH) printf 'macromate-%s-1-x86_64.pkg.tar.zst\n' "$2" ;;
    *) exit 2 ;;
esac
