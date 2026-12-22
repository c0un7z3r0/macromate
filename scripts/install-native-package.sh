#!/usr/bin/env bash
# Install a native package in a disposable CI verification environment.
# Documentation must be installed even if the minimal image normally
# excludes it. Do not use this script on a developer's host by default.
set -euo pipefail
if [[ $# != 2 ]]; then
    echo "Usage: $0 DEB|RPM|ARCH PACKAGE_FILE" >&2
    exit 2
fi
format="$1"
package="$(realpath -e -- "$2")"
if [[ ! -f "$package" ]]; then
    echo "Not a package file: $package" >&2
    exit 2
fi

case "$format" in
    DEB)
        # dpkg processes path filters in order. Override container-specific
        # documentation exclusions for MacroMate only.
        apt-get install -y \
            -o 'Dpkg::Options::=--path-include=/usr/share/doc/macromate' \
            -o 'Dpkg::Options::=--path-include=/usr/share/doc/macromate/*' \
            -o 'Dpkg::Options::=--path-include=/usr/share/licenses/macromate' \
            -o 'Dpkg::Options::=--path-include=/usr/share/licenses/macromate/*' \
            "$package"
        ;;
    RPM)
        # An empty tsflags list clears the container's inherited nodocs flag.
        dnf --setopt=tsflags= install -y "$package"
        ;;
    ARCH)
        # Resolve Include directives before removing NoExtract. Keep the
        # image's actual pacman.conf, repositories and signature policy intact.
        config="$(mktemp)"
        trap 'rm -f -- "$config"' EXIT
        pacman-conf | sed -E '/^[[:space:]]*NoExtract[[:space:]]*=/d' > "$config"
        test -s "$config"
        pacman --config "$config" -U --noconfirm "$package"
        ;;
    *)
        echo "Unsupported native package format: $format" >&2
        exit 2
        ;;
esac
