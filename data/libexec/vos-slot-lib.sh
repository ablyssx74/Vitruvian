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

# vos_record_image_changes NEW FILE: write FILE, the files of /usr and /system that differ between the running image and
# the image in NEW. vos-overlay-sweep needs that list on the first start of the new image; comparing the two images
# takes many seconds, so the upgrade does it (while the desktop is in use) instead of that start. The comparison is the
# sweep's own (path, size, date, permissions, owner). Nothing is written when it fails: the sweep then compares itself.
# (Needs a private mount namespace: it looks at the running image without the layers over it.)
vos_record_image_changes() {
	_ic_new="$1"; _ic_file="$2"
	_ic_old=$(mktemp -d /run/vos-running.XXXXXX) || return 0
	mount --bind / "$_ic_old" || { rmdir "$_ic_old"; return 0; }
	_ic_tmp=$(mktemp -d /run/vos-changes.XXXXXX) && mkdir -p "$(dirname "$_ic_file")" && {
		printf 'from=%s\n' "$(cat "$_ic_old/usr/lib/vos/image-version" 2>/dev/null)"
		printf 'to=%s\n' "$(cat "$_ic_new/usr/lib/vos/image-version" 2>/dev/null)"
		for _ic_l in usr system; do
			find "$_ic_old/$_ic_l" -type f -printf '%P\t%s %T@ %m %U %G\n' 2>/dev/null | LC_ALL=C sort > "$_ic_tmp/old"
			find "$_ic_new/$_ic_l" -type f -printf '%P\t%s %T@ %m %U %G\n' 2>/dev/null | LC_ALL=C sort > "$_ic_tmp/new"
			[ -s "$_ic_tmp/old" ] && [ -s "$_ic_tmp/new" ] || exit 1
			LC_ALL=C comm -13 "$_ic_tmp/old" "$_ic_tmp/new" | cut -f1 | sed "s#^#/$_ic_l/#"
		done
	} > "$_ic_file.new" && mv -f "$_ic_file.new" "$_ic_file"
	rm -f "$_ic_file.new"
	[ -z "${_ic_tmp:-}" ] || rm -rf "$_ic_tmp"
	umount "$_ic_old" && rmdir "$_ic_old"
	return 0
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

# vos_mkfs FS DEV LABEL: the file system of the slots and the data partition (xfs or ext4).
# ext4 gets 1024-byte inodes, so the small attributes of V\OS programs fit in the inode, and ea_inode, which stores a
# large attribute value (an icon, Pe's resources) in an inode of its own: without these a program's attributes run out
# at about 4 KiB ("No space left on device").
vos_mkfs() {
	case "$1" in
	xfs)  mkfs.xfs -q -f -L "$3" "$2" ;;
	ext4) mkfs.ext4 -q -F -I 1024 -O ea_inode -L "$3" "$2" ;;
	*)    die "the file system $1 is not supported (xfs or ext4)" ;;
	esac
}

# vos_cur_slot: the slot (a or b) this system was started from. GRUB passes vos.slot=; systems installed
# before that had root=LABEL=vos-X.
vos_cur_slot() {
	_cs=$(sed -n 's/.*[ ]vos\.slot=\([ab]\).*/\1/p' /proc/cmdline | head -n1)
	[ -n "$_cs" ] || _cs=$(sed -n 's/.*root=LABEL=vos-\([ab]\).*/\1/p' /proc/cmdline | head -n1)
	printf '%s' "$_cs"
}

# vos_dev_by_label LABEL: the partition with that file system label on the disk this system runs from. Two V\OS
# installs in one computer have the same labels (vos-a, vos-b, vos-data, VOSESP): the one of this disk is the right
# one, never the one of the other disk. Without a running slot (the live system) it is the first partition found.
vos_dev_by_label() {
	_dl_root=$(findmnt -no SOURCE / 2>/dev/null | head -n1)
	_dl_disk=
	case "$_dl_root" in /dev/*) _dl_disk=$(lsblk -no PKNAME "$_dl_root" 2>/dev/null | head -n1) ;; esac
	if [ -n "$_dl_disk" ]; then
		for _dl_p in $(lsblk -lnpo NAME "/dev/$_dl_disk" 2>/dev/null | tail -n +2); do
			[ "$(blkid -s LABEL -o value "$_dl_p" 2>/dev/null)" = "$1" ] && { printf '%s\n' "$_dl_p"; return 0; }
		done
	fi
	blkid -L "$1" 2>/dev/null
}

# vos_write_ids FILE ESPDEV ADEV BDEV DATADEV: the file system UUIDs of this disk's partitions, as a GRUB script
# (next to grub.cfg). The boot menu uses them instead of the labels, which two installs in one computer share.
vos_write_ids() {
	_wi_u() { blkid -s UUID -o value "$1" 2>/dev/null; }
	{
		printf '# V\\OS: the partitions of this disk (written by the installer and by upgrade-system)\n'
		printf 'set vos_esp_uuid=%s\nset vos_uuid_a=%s\nset vos_uuid_b=%s\nset vos_uuid_data=%s\n' \
			"$(_wi_u "$2")" "$(_wi_u "$3")" "$(_wi_u "$4")" "$(_wi_u "$5")"
	} > "$1.new" && mv -f "$1.new" "$1"
}

# vos_data_fstype: the file system this system's data partition has, which the slots have too (xfs when unknown).
vos_data_fstype() {
	_vd=$(vos_dev_by_label vos-data 2>/dev/null) && _vf=$(blkid -o value -s TYPE "$_vd" 2>/dev/null)
	case "${_vf:-}" in ext4) printf ext4 ;; *) printf xfs ;; esac
}

# vos_slot_format DEV LABEL: the idle slot gets the file system the system was installed with.
vos_slot_format() { vos_mkfs "$(vos_data_fstype)" "$1" "$2"; }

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

# vos_write_grub_cfg DEST: write the A/B boot menu (grub.cfg) to DEST. The menu is part of the
# image, so an upgrade rewrites it from the NEW image (upgrade-system) and a fresh install
# writes it from the installer. The grubenv next to it (vos_slot, vos_next, vos_extra) is not touched.
vos_write_grub_cfg() {
	# The upgrade-system of an older release does not record the image changes itself, but it calls this function from
	# the NEW image (to make $WORK/grub.cfg.new, with the new slot mounted on $T): recorded from here, the first start of
	# this release is already quick.
	if [ -z "${VOS_CHANGES_DONE:-}" ] && [ "${1##*/}" = grub.cfg.new ] && [ -n "${WORK:-}" ] && [ -n "${T:-}" ] \
		&& [ -d "$T/usr" ]; then
		( vos_record_image_changes "$T" "$WORK/image-changes" ) || true
	fi
	cat > "$1.part" <<'XEOF3'
# V\OS A/B boot. grubenv (this directory) holds:
#   vos_slot   the slot that is known to boot (a or b)
#   vos_next   set by upgrade-system: try this slot once. GRUB clears it before booting, so
#              if the new system never calls vos-boot-good the next boot is vos_slot again.
#   vos_extra  extra kernel arguments (empty normally)
# Kernels and initrds live on the ESP (/vos/a, /vos/b): GRUB never has to read the slots' file system.
insmod all_video
set timeout=3
set default=0
load_env
if [ -z "$vos_slot" ]; then set vos_slot=a; fi
set vos_boot=$vos_slot
if [ -n "$vos_next" ]; then
    set vos_boot=$vos_next
    set vos_next=
    save_env vos_next
fi
if [ "$vos_boot" = a ]; then set vos_other=b; else set vos_other=a; fi
# The partitions of THIS disk by UUID (vos-ids.cfg, next to this file). Labels are only the fallback: two V\OS
# installs in one computer share them.
insmod search_fs_uuid
if [ -f $prefix/vos-ids.cfg ]; then source $prefix/vos-ids.cfg; fi
set vos_root_a=LABEL=vos-a
set vos_root_b=LABEL=vos-b
if [ -n "$vos_uuid_a" ]; then set vos_root_a=UUID=$vos_uuid_a; fi
if [ -n "$vos_uuid_b" ]; then set vos_root_b=UUID=$vos_uuid_b; fi
if [ "$vos_boot" = a ]; then set vos_root_boot=$vos_root_a; set vos_root_other=$vos_root_b; else set vos_root_boot=$vos_root_b; set vos_root_other=$vos_root_a; fi
set vos_data_arg=
if [ -n "$vos_uuid_data" ]; then set vos_data_arg=vos.data=UUID=$vos_uuid_data; fi
function vos_esp {
    if [ -n "$vos_esp_uuid" ]; then search --no-floppy --fs-uuid --set=root $vos_esp_uuid; else search --no-floppy --label --set=root VOSESP; fi
}
# Default boot tweaks: cryptomgr.notests skips the kernel crypto self-tests (faster boot),
# rcupdate.rcu_expedited=1 shortens RCU grace periods (faster boot, module loads).
set vos_cmd="ro vos.stateless console=tty0 console=ttyS0,115200 cryptomgr.notests rcupdate.rcu_expedited=1 $vos_extra"

menuentry 'Stateless V\OS (unofficial)' {
    vos_esp
    set vos_bundle_args=
    if [ -f /vos/$vos_boot/args ]; then source /vos/$vos_boot/args; fi
    linux /vos/$vos_boot/vmlinuz root=$vos_root_boot vos.slot=$vos_boot $vos_data_arg $vos_cmd $vos_bundle_args quiet splash loglevel=3 systemd.show_status=false
    initrd /vos/$vos_boot/initrd.img
}
menuentry 'Stateless V\OS (unofficial) - previous version' {
    vos_esp
    set vos_bundle_args=
    if [ -f /vos/$vos_other/args ]; then source /vos/$vos_other/args; fi
    linux /vos/$vos_other/vmlinuz root=$vos_root_other vos.slot=$vos_other $vos_data_arg $vos_cmd $vos_bundle_args quiet splash loglevel=3
    initrd /vos/$vos_other/initrd.img
}
menuentry 'Stateless V\OS (unofficial) - reset settings (/etc back to the defaults)' {
    vos_esp
    set vos_bundle_args=
    if [ -f /vos/$vos_boot/args ]; then source /vos/$vos_boot/args; fi
    linux /vos/$vos_boot/vmlinuz root=$vos_root_boot vos.slot=$vos_boot $vos_data_arg $vos_cmd $vos_bundle_args vos.reset-etc quiet splash loglevel=3
    initrd /vos/$vos_boot/initrd.img
}
menuentry 'Stateless V\OS (unofficial) - check the data disk' {
    vos_esp
    set vos_bundle_args=
    if [ -f /vos/$vos_boot/args ]; then source /vos/$vos_boot/args; fi
    linux /vos/$vos_boot/vmlinuz root=$vos_root_boot vos.slot=$vos_boot $vos_data_arg $vos_cmd $vos_bundle_args vos.check-disk console=tty0 plymouth.enable=0 loglevel=3
    initrd /vos/$vos_boot/initrd.img
}
menuentry 'Stateless V\OS (unofficial) - full initramfs, try this if the first entry does not find the disk' {
    insmod part_gpt
    insmod fat
    vos_esp
    linux /vos/$vos_boot/vmlinuz root=$vos_root_boot vos.slot=$vos_boot $vos_data_arg $vos_cmd $vos_bundle_args quiet splash loglevel=3
    initrd /vos/$vos_boot/initrd.full.img
}
menuentry 'Stateless V\OS (unofficial) - Safe Mode' {
    vos_esp
    linux /vos/$vos_boot/vmlinuz root=$vos_root_boot vos.slot=$vos_boot $vos_data_arg $vos_cmd nomodeset acpi=off noapic nosmp ignore_loglevel systemd.show_status=true vitruvian.safemode vitruvian.disable_user_addons
    initrd /vos/$vos_boot/initrd.full.img
}
menuentry 'Stateless V\OS (unofficial) - Debug' {
    vos_esp
    linux /vos/$vos_boot/vmlinuz root=$vos_root_boot vos.slot=$vos_boot $vos_data_arg $vos_cmd ignore_loglevel systemd.show_status=true vitruvian.sshdebug
    initrd /vos/$vos_boot/initrd.full.img
}
menuentry 'Stateless V\OS (unofficial) - Recovery' {
    vos_esp
    linux /vos/$vos_boot/vmlinuz root=$vos_root_boot vos.slot=$vos_boot $vos_data_arg $vos_cmd ignore_loglevel vitruvian.recovery systemd.unit=rescue.target
    initrd /vos/$vos_boot/initrd.full.img
}
XEOF3
	mv -f "$1.part" "$1"
}
