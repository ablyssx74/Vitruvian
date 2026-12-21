#!/bin/bash
# Build the NVIDIA driver as a V\OS bundle (.vosbundle) for ONE kernel, ahead of time.
#
#   vos-make-nvidia-bundle.sh --run NVIDIA-Linux-x86_64-VER.run (--headers linux-headers-KVER.deb | --syssrc /usr/src/linux-headers-KVER) \
#        --kver KVER --vos-nvidia path/to/vos-nvidia --out DIR [--version VER]
#
# Runs in the build environment (needs gcc, make, bash, coreutils, tar, xz; no root). The bundle holds:
#   usr/lib/modules/KVER/updates/nvidia*.ko   the open kernel modules built against that kernel's headers
#   usr/lib/x86_64-linux-gnu/...              NVIDIA's 64-bit libraries (same file plan as vos-nvidia's nv_plan)
#   usr/lib/firmware/nvidia/VER/              GSP firmware
#   usr/share/{vulkan,glvnd,egl}/...          vendor JSON files
#   usr/lib/modprobe.d/vos-nvidia.conf        modeset and nouveau off (/etc is not part of a bundle)
# bundle info: requires_kernel=KVER (installing on another kernel is refused), post=depmod ldconfig,
# kernel_args=... (nouveau off, KMS on; written to the slot's boot arguments by vos-bundle).
#
# Licence: NVIDIA's installer file is NOT redistributable by us without checking NVIDIA's licence terms; build the
# bundle locally from the file the user downloaded, and publish nothing until that is settled.
set -eu
die() { echo "vos-make-nvidia-bundle: $*" >&2; exit 1; }

run= headers= syssrc= kver= plan= out= ver=
while [ $# -gt 0 ]; do
	case $1 in
	--run) run=$2; shift 2 ;;
	--headers) headers=$2; shift 2 ;;
	--syssrc) syssrc=$2; shift 2 ;;
	--kver) kver=$2; shift 2 ;;
	--vos-nvidia) plan=$2; shift 2 ;;
	--out) out=$2; shift 2 ;;
	--version) ver=$2; shift 2 ;;
	*) die "unknown option $1" ;;
	esac
done
[ -f "$run" ] && { [ -f "$headers" ] || [ -d "$syssrc" ]; } && [ -n "$kver" ] && [ -f "$plan" ] && [ -n "$out" ] \
	|| die "usage: --run FILE (--headers DEB | --syssrc DIR) --kver KVER --vos-nvidia FILE --out DIR [--version V]"

nv=$(sed -n 's/^NV_VER=//p' "$plan" | head -1)
want=$(sed -n 's/^NV_SHA256=//p' "$plan" | head -1)
[ "$(sha256sum "$run" | cut -d' ' -f1)" = "$want" ] || die "the installer file does not match the checksum in vos-nvidia"
[ -n "$ver" ] || ver=$nv-1

w=$(mktemp -d "${TMPDIR:-/tmp}/nvbundle.XXXXXX")
trap 'rm -rf "$w"' EXIT
mkdir -p "$w/hdr" "$w/stage" "$out"

echo "unpacking the installer"
sh "$run" -x --target "$w/ex" > /dev/null
if [ -d "$syssrc" ]; then
	# the headers of the running system (/usr/src/linux-headers-KVER), as on an installed V\OS
	sys=$syssrc
else
	echo "unpacking the kernel headers"
	dpkg-deb -x "$headers" "$w/hdr"
	sys=$(ls -d "$w/hdr"/usr/src/linux-headers-"$kver" 2> /dev/null | head -1)
	[ -n "$sys" ] || die "no usr/src/linux-headers-$kver in $headers"
fi

echo "building the modules for $kver"
make -C "$w/ex/kernel-open" -j"$(nproc)" NV_EXCLUDE_BUILD_MODULES=nvidia-peermem \
	KERNEL_UNAME="$kver" SYSSRC="$sys" SYSOUT="$sys" modules > "$w/build.log" 2>&1 \
	|| { tail -30 "$w/build.log"; die "module build failed"; }
mods="nvidia nvidia-uvm nvidia-modeset nvidia-drm"
d=$w/stage/usr/lib/modules/$kver/updates
mkdir -p "$d"
for m in $mods; do
	[ -f "$w/ex/kernel-open/$m.ko" ] || die "$m.ko was not built"
	install -m 0644 "$w/ex/kernel-open/$m.ko" "$d/$m.ko"
done

echo "libraries and firmware"
LIBDIR=/usr/lib/x86_64-linux-gnu; NV_VER=$nv
eval "$(sed -n '/^nv_plan() {/,/^}/p' "$plan")"
nv_plan "$w/ex" | while read -r kind a b c; do
	case $kind in
	F) [ -f "$w/ex/$a" ] || die "missing in the installer: $a"
		install -D -m "$c" "$w/ex/$a" "$w/stage$b" ;; # nvidia-modprobe is setuid: it creates /dev/nvidia* for nvidia-smi and CUDA
	L) mkdir -p "$(dirname "$w/stage$a")"; ln -sfn "$b" "$w/stage$a" ;;
	esac
done
# firmware lives under /usr/lib/firmware on a merged-usr system
if [ -d "$w/stage/lib/firmware" ]; then
	mkdir -p "$w/stage/usr/lib"; mv "$w/stage/lib/firmware" "$w/stage/usr/lib/firmware"; rmdir "$w/stage/lib"
fi
# glvnd's own link, the image already has it
rm -f "$w/stage/usr/lib/x86_64-linux-gnu/libGLX_indirect.so.0"

mkdir -p "$w/stage/usr/lib/modprobe.d"
printf 'options nvidia-drm modeset=1 fbdev=1\nblacklist nouveau\noptions nouveau modeset=0\n' \
	> "$w/stage/usr/lib/modprobe.d/vos-nvidia.conf"
mkdir -p "$w/stage/usr/share/doc/vos-nvidia-bundle"
printf 'NVIDIA %s open kernel modules and 64-bit libraries, built for kernel %s.\nSource: NVIDIA-Linux-x86_64-%s.run (sha256 %s)\n' \
	"$nv" "$kver" "$nv" "$want" > "$w/stage/usr/share/doc/vos-nvidia-bundle/README"

# the tool's own pack command writes the info file and the archive
here=$(cd "$(dirname "$0")" && pwd)
pack=$here/../libexec/vos-bundle
[ -f "$pack" ] || pack=$here/../../data/libexec/vos-bundle
[ -f "$pack" ] || pack=$(command -v vos-bundle || true)
[ -n "$pack" ] && [ -f "$pack" ] || die "vos-bundle not found (looked in $here/../libexec and ../../data/libexec)"
f=$out/vos-nvidia-driver-$ver-kernel-$kver.vosbundle
REQUIRES_KERNEL=$kver POST="depmod ldconfig" \
	KERNEL_ARGS="modprobe.blacklist=nouveau nvidia-drm.modeset=1 nvidia-drm.fbdev=1" \
	sh "$pack" pack "$w/stage" vos-nvidia-driver "$ver" "$f"
echo "done: $f"
