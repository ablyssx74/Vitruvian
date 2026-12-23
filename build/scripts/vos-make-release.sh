#!/bin/sh
# Make the files of an upgrade release from a system image (the squashfs inside the ISO):
#   vos-make-release.sh --image FILE.squashfs --key release.key --out DIR [--version V] [--iso FILE.iso]
# Writes DIR/manifest, DIR/manifest.sig and DIR/vos-system-<version>-unofficial.squashfs (and, with --iso, a copy of the
# installer as DIR/vos-stateless-unofficial-<version>.iso). This is not the official V\OS: the names say so. Upload all
# as assets of one GitHub release; upgrade-system reads <release>/manifest.
# The key is an Ed25519 private key:  openssl genpkey -algorithm ed25519 -out release.key
# its public half goes into the image:  openssl pkey -in release.key -pubout -out release.pub
set -eu
IMG=""; KEY=""; OUT=""; VER=""; ISO=""
while [ $# -gt 0 ]; do
	case "$1" in
	--image) IMG="$2"; shift 2 ;;
	--key) KEY="$2"; shift 2 ;;
	--out) OUT="$2"; shift 2 ;;
	--version) VER="$2"; shift 2 ;;
	--iso) ISO="$2"; shift 2 ;;
	*) echo "unknown option: $1" >&2; exit 2 ;;
	esac
done
[ -f "$IMG" ] && [ -f "$KEY" ] && [ -n "$OUT" ] || { sed -n '2,8p' "$0"; exit 2; }
[ -z "$ISO" ] || [ -f "$ISO" ] || { echo "no such file: $ISO" >&2; exit 2; }
if [ -z "$VER" ]; then
	VER=$(unsquashfs -cat "$IMG" var/lib/dpkg/status 2>/dev/null \
		| awk '/^Package: vos$/ {f=1; next} f && /^Version:/ {print $2; exit} /^$/ {f=0}')
fi
[ -n "$VER" ] || { echo "cannot read the version from the image; give --version" >&2; exit 1; }
safe=$(printf '%s' "$VER" | tr -c 'A-Za-z0-9._\n-' '-')
name="vos-system-$safe-unofficial.squashfs"
mkdir -p "$OUT"
cp -f "$IMG" "$OUT/$name"
[ -z "$ISO" ] || cp -f "$ISO" "$OUT/vos-stateless-unofficial-$safe.iso"
{
	echo "version=$VER"
	echo "image=$name"
	echo "image_sha256=$(sha256sum "$OUT/$name" | cut -d' ' -f1)"
	echo "image_size=$(stat -c %s "$OUT/$name")"
	echo "date=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
} > "$OUT/manifest"
openssl pkeyutl -sign -inkey "$KEY" -rawin -in "$OUT/manifest" -out "$OUT/manifest.sig"
echo "release $VER written to $OUT:"; ls -l "$OUT"
