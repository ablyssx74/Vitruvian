#!/bin/sh
# Regression test for vos-bundle (run as root on a stateless V\OS system, not on a build host).
#
# A bundle that replaces a file of the system image (SnakeTracker replaces /system/Tracker and /system/Deskbar)
# is removed and installed again, the way Ablyss Package Manager updates an app, while a program has that file open.
# Before the fix the second install failed with "tar: ...: Cannot open: File exists" and "copying failed; rolled back",
# because remove deleted the file only in the layer behind the overlay and the overlay kept showing it.
#
# Usage: sudo sh vos-bundle-replaced-open.sh [PATH-OF-vos-bundle]     (default: vos-bundle from PATH)
# Exit status 0 = passed, 1 = failed, 2 = cannot run here. A pass leaves nothing behind. After a FAIL the overlay can
# keep a stale view of the file until the next reboot, so reboot before running the test again.
VB=${1:-vos-bundle}
NAME=vos-selftest-replaced
TARGET=/system/data/welcome/index.html   # a harmless file of the image
fail() { echo "FAIL: $*"; cleanup; exit 1; }
skip() { echo "SKIP: $*"; exit 2; }
cleanup() {
	[ -z "${HOLD:-}" ] || kill $HOLD 2>/dev/null
	"$VB" remove "$NAME" >/dev/null 2>&1
	rm -rf "${W:-/nonexistent}"
}
[ "$(id -u)" = 0 ] || skip "run as root"
grep -q ' /system overlay ' /proc/mounts || skip "this is not a stateless system (no /system overlay)"
[ -f "$TARGET" ] || skip "$TARGET is not in this image"
grep -qxF "$TARGET" /data/bundles/*/files 2>/dev/null && skip "$TARGET belongs to a bundle already"
[ ! -e "/data/bundles/$NAME" ] || skip "$NAME is already installed"

W=$(mktemp -d /tmp/vbtest.XXXXXX) || skip "no temp dir"
cp "$TARGET" "$W/original" || skip "cannot read $TARGET"
mkdir -p "$W/root/system/data/welcome"
echo "vos-bundle selftest copy" > "$W/root/system/data/welcome/index.html"
"$VB" pack "$W/root" "$NAME" 1 "$W/$NAME.vosbundle" >/dev/null || fail "could not pack the test bundle"

for round in 1 2 3; do
	"$VB" install "$W/$NAME.vosbundle" >"$W/log" 2>&1 || { cat "$W/log"; fail "install failed in round $round"; }
	grep -q 'selftest copy' "$TARGET" || fail "round $round: the bundle's file is not what $TARGET shows"
	# a program that has the file open (a running Tracker has its executable open the same way)
	sleep 600 < "$TARGET" & HOLD=$!
	"$VB" remove "$NAME" >"$W/log" 2>&1 || { cat "$W/log"; fail "remove failed in round $round"; }
	cmp -s "$W/original" "$TARGET" || fail "round $round: after remove, $TARGET does not show the image's original"
	kill $HOLD 2>/dev/null; HOLD=
done
# the last round's file is gone for good: nothing left in the layer behind the overlay
[ -z "$(find /data/system-layer/upper -type c 2>/dev/null)" ] || fail "a whiteout is left in the system layer"
rm -rf "$W"
echo "PASS: vos-bundle replace, remove (file open) and install again, 3 rounds"
exit 0
