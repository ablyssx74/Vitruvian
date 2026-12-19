#!/bin/bash
# Create the linux-image-<flavour> / linux-headers-<flavour> meta packages for a
# custom kernel, so packages that depend on Debian's meta names (nexus-dkms:
# "linux-headers-amd64 | ...") are satisfied by it instead of apt pulling
# Debian's own kernel in alongside.
#
# Usage: make-kernel-metas.sh OUTDIR RELEASE [FLAVOUR]   (e.g. 7.3.9-vos-bore amd64)
set -euo pipefail
OUTDIR=$(realpath "$1"); REL=$2; FLAVOUR=${3:-amd64}
VER=${REL%%-*}+vos1
WORK=$(mktemp -d); trap 'rm -rf "$WORK"' EXIT
for kind in image headers; do
    pkg=linux-$kind-$FLAVOUR
    mkdir -p "$WORK/$pkg/DEBIAN"
    cat > "$WORK/$pkg/DEBIAN/control" <<CTL
Package: $pkg
Version: $VER
Architecture: amd64
Maintainer: Vitruvian <noreply@localhost>
Depends: linux-$kind-$REL
Section: kernel
Priority: optional
Description: Vitruvian custom kernel meta package ($kind)
 Depends on linux-$kind-$REL and stands in for Debian's $pkg.
CTL
    dpkg-deb --root-owner-group --build "$WORK/$pkg" "$OUTDIR/${pkg}_${VER}_amd64.deb" >/dev/null
done
echo ">> Meta packages for $REL written to $OUTDIR"
