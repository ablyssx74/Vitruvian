# V\OS: shared code that puts an image into a system slot (used by vos-stateless-install
# and upgrade-system). Source it; the caller sets T (where the slot is mounted) and may define
# log() and die().
type log >/dev/null 2>&1 || log() { printf '%s\n' "$*" >&2; }
type die >/dev/null 2>&1 || die() { log "error: $*"; exit 1; }

# vos_slot_unpack SRC DEST: SRC is a squashfs file, a directory, or / (the running system).
vos_slot_unpack() {
	_su_src="$1"; _su_dst="$2"
	if [ -f "$_su_src" ]; then
		modprobe squashfs 2>/dev/null || true
		_su_mnt=$(mktemp -d /run/vos-squash.XXXXXX)
		mount -t squashfs -o ro,loop "$_su_src" "$_su_mnt" || { rmdir "$_su_mnt"; die "cannot mount $_su_src"; }
		rsync -aHAX --numeric-ids "$_su_mnt"/ "$_su_dst"/ || { umount "$_su_mnt"; die "copying the image failed"; }
		umount "$_su_mnt"; rmdir "$_su_mnt"
	elif [ "$_su_src" = / ]; then
		_su_ex=/usr/share/vos/installer/excludes.list
		rsync -aHAXx --numeric-ids --exclude-from="$_su_ex" --exclude=/run/vos-stateless-install / "$_su_dst"/
	else
		rsync -aHAX --numeric-ids "$_su_src"/ "$_su_dst"/
	fi
}

# vos_image_version DIR: version of the vos package in the dpkg database of a tree.
vos_image_version() {
	[ -f "$1/var/lib/dpkg/status" ] || return 0
	awk '/^Package: vos$/ {f=1; next} f && /^Version:/ {print $2; exit} /^$/ {f=0}' "$1/var/lib/dpkg/status"
}

# vos_write_bundle_args FILE KVER: kernel arguments the installed bundles ask for, as a GRUB script.
# A bundle that was built for another kernel contributes nothing (its modules would not load).
vos_write_bundle_args() {
	_wa_args=""
	for _wa_d in /data/bundles/*/; do
		[ -f "${_wa_d}info" ] || continue
		_wa_k=$(sed -n 's/^kernel_args=//p' "${_wa_d}info")
		[ -n "$_wa_k" ] || continue
		_wa_r=$(sed -n 's/^requires_kernel=//p' "${_wa_d}info")
		[ -z "$_wa_r" ] || [ "$_wa_r" = "$2" ] || continue
		_wa_args="$_wa_args $_wa_k"
	done
	mkdir -p "$(dirname "$1")"
	printf 'set vos_bundle_args="%s"\n' "${_wa_args# }" > "$1.new" && mv -f "$1.new" "$1"
}

# vos_slot_format DEV LABEL
vos_slot_format() { mkfs.xfs -q -f -L "$2" "$1"; }

# vos_slot_umount_chroot: undo the bind mounts vos_slot_prepare made under $T.
vos_slot_umount_chroot() {
	for _m in "$T/efi" "$T/proc" "$T/sys" "$T/dev"; do umount "$_m" 2>/dev/null || true; done
}

# vos_slot_prepare ESPDEV SLOT: the slot is mounted at $T and holds a fresh copy of the image.
# Removes live-session leftovers, rebuilds the initramfs, puts the kernel and initrd on the ESP
# under /vos/SLOT. Leaves /dev /proc /sys mounted under $T (see vos_slot_umount_chroot).
vos_slot_prepare() {
	_sp_esp="$1"; _sp_slot="$2"
	mkdir -p "$T/data" "$T/efi" "$T/proc" "$T/sys" "$T/dev" "$T/run" "$T/tmp"
	# /var is the user's at run time, so the image's own version is recorded under /usr
	mkdir -p "$T/usr/lib/vos"
	vos_image_version "$T" > "$T/usr/lib/vos/image-version"
	# what the image itself contains, for vos-bundle's dependency check (/var is the user's, not the image's)
	mkdir -p "$T/usr/share/vos" && cp "$T/var/lib/dpkg/status" "$T/usr/share/vos/image-dpkg-status" 2>/dev/null || true
	rm -f "$T/var/lib/systemd/linger/vos-live" "$T/etc/vos/live" "$T/etc/sudoers.d/vos-live" \
		"$T/usr/share/polkit-1/rules.d/49-vitruvian-installer.rules" "$T/etc/polkit-1/rules.d/49-vos-live.rules"
	rm -rf "$T/home/vos-live"
	mount --bind /dev "$T/dev"; mount -t proc proc "$T/proc"; mount -t sysfs sys "$T/sys"
	_sp_ch="chroot $T /usr/bin/env PATH=/usr/sbin:/usr/bin:/sbin:/bin DEBIAN_FRONTEND=noninteractive"
	$_sp_ch dpkg --purge vos-live-session >/dev/null 2>&1 || true
	$_sp_ch groupdel vos-live 2>/dev/null || true
	rm -f "$T"/etc/systemd/system/*.wants/userbootscript@vos-live.service
	$_sp_ch passwd -l root >/dev/null 2>&1 || true
	mkdir -p "$T/etc/initramfs-tools/conf.d"; echo RESUME=none > "$T/etc/initramfs-tools/conf.d/resume"
	rm -f "$T"/usr/share/initramfs-tools/hooks/live* "$T"/usr/share/initramfs-tools/scripts/live* \
		"$T"/etc/initramfs-tools/conf.d/live*
	$_sp_ch dpkg --purge --force-all live-boot live-boot-initramfs-tools live-config live-config-systemd live-tools \
		>/dev/null 2>&1 || true
	$_sp_ch dpkg --configure -a >/dev/null 2>&1 || true
	# the root is read-only at boot; no fstab entry for it, the ESP is found by its partition type
	: > "$T/etc/fstab"
	_sp_kver=$(ls "$T/boot" | sed -n 's/^vmlinuz-//p' | sort -V | tail -1)
	[ -n "$_sp_kver" ] || die "no kernel in the image"
	# two initramfs: the full one (every driver; a boot entry for hardware the short one misses) and the fast
	# one (every disk and filesystem driver, no network/graphics/firmware: those load from the root later)
	rm -f "$T/etc/initramfs-tools/conf.d/vos-fast"
	$_sp_ch update-initramfs -u -k "$_sp_kver" >/dev/null 2>&1 || die "update-initramfs failed"
	[ -s "$T/boot/initrd.img-$_sp_kver" ] || die "no initrd for $_sp_kver"
	cp "$T/boot/initrd.img-$_sp_kver" "$T/boot/initrd.full.img-$_sp_kver"
	echo MODULES=list > "$T/etc/initramfs-tools/conf.d/vos-fast"
	# the kms hook always adds the i915, radeon and nouveau drivers (and nouveau's 60 MB of firmware): not needed to
	# find the root, the desktop's graphics driver loads from the root filesystem
	_sp_kms="$T/usr/share/initramfs-tools/hooks/kms"
	[ -f "$_sp_kms" ] && mv "$_sp_kms" "$_sp_kms.off"
	if $_sp_ch update-initramfs -u -k "$_sp_kver" >/dev/null 2>&1 && [ -s "$T/boot/initrd.img-$_sp_kver" ]; then _sp_fast=ok; else _sp_fast=
	fi
	[ -f "$_sp_kms.off" ] && mv "$_sp_kms.off" "$_sp_kms"
	if [ -n "$_sp_fast" ]; then :; else
		# the short one is only an optimisation: fall back to the full one
		cp "$T/boot/initrd.full.img-$_sp_kver" "$T/boot/initrd.img-$_sp_kver"
	fi
	# the installed system must not keep MODULES=list: a later update-initramfs in the live system builds the full one
	rm -f "$T/etc/initramfs-tools/conf.d/vos-fast"
	ln -sfn "boot/vmlinuz-$_sp_kver" "$T/vmlinuz"
	ln -sfn "boot/initrd.img-$_sp_kver" "$T/initrd.img"
	mount "$_sp_esp" "$T/efi" || die "cannot mount the ESP $_sp_esp"
	mkdir -p "$T/efi/vos/$_sp_slot"
	cp "$T/boot/vmlinuz-$_sp_kver" "$T/efi/vos/$_sp_slot/vmlinuz.new"
	cp "$T/boot/initrd.img-$_sp_kver" "$T/efi/vos/$_sp_slot/initrd.img.new"
	cp "$T/boot/initrd.full.img-$_sp_kver" "$T/efi/vos/$_sp_slot/initrd.full.img.new"
	sync
	mv -f "$T/efi/vos/$_sp_slot/vmlinuz.new" "$T/efi/vos/$_sp_slot/vmlinuz"
	mv -f "$T/efi/vos/$_sp_slot/initrd.full.img.new" "$T/efi/vos/$_sp_slot/initrd.full.img"
	mv -f "$T/efi/vos/$_sp_slot/initrd.img.new" "$T/efi/vos/$_sp_slot/initrd.img"
	vos_write_bundle_args "$T/efi/vos/$_sp_slot/args" "$_sp_kver"
	umount "$T/efi"
	VOS_SLOT_KVER=$_sp_kver
}
