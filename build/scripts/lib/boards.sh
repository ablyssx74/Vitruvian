#!/bin/sh

BOARD_TYPES="efi-generic raspberry rpi-arm32 rockchip rockpro64 pinebook-pro firefly-rk3399 nanopc-t4 nanopi-neo4 roc-pc rock-4se puma-rk3399 rock-4c-plus rk3399-evb allwinner allwinner-h3 allwinner-olinuxino allwinner-olinuxino-emmc allwinner-pine64-lts allwinner-pinebook allwinner-pinephone allwinner-pinetab allwinner-sopine allwinner-teres allwinner-nanopi-neo2 allwinner-nanopi-neo-plus2 allwinner-orangepi-zero-plus2 allwinner-orangepi-one-plus beagle beagleboneai64 beaglebone nxp amlogic qcom mvebu visionfive2 licheerv sifive-unmatched"

board_is_type() {
    case " $BOARD_TYPES " in
        *" $1 "*)
            return 0
            ;;
        *)
            return 1
            ;;
    esac
}


board_config() {
    _type="$1"
    _field="$2"
    board_is_type "$_type" \
        || die "unknown board: $_type (see: bake build --list-boards)"
    case "$_type" in
        efi-generic)
            case "$_field" in
                arch)           printf 'arm64' ;;
                # Listed by --list-boards, but no image creator exists yet;
                # bake dies on the empty creator before the build starts.
                creator)        printf '' ;;
                # Unreachable while there is no creator; asking for the
                # package set is still an error, not an empty answer.
                packages)       die "efi-generic has no package set: no image creator" ;;
                label)          printf 'Generic arm64 EFI' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'efi' ;;
                boot_size_mb)   printf '513' ;;
                root_fs)        printf 'xfs' ;;
                bootloader)     printf 'grub' ;;
                extra_pkgs)     printf 'grub-efi-arm64 grub-efi-arm64-bin' ;;
            esac
            ;;
        raspberry)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'raspberry' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 raspi-firmware dosfstools rsync firmware-brcm80211 bluez-firmware' ;;
                # One image for every arm64 Pi: the VideoCore firmware picks
                # the DTB by board revision out of /boot/firmware (Debian's own
                # raspi-firmware hook copies the same broadcom/*.dtb set).
                # No Pi 5 in the label on purpose: trixie's kernel has no SD
                # host driver for its brcm,bcm2712-sdhci (sdhci-brcmstb only
                # ships with Debian 14), so a trixie image cannot mount root on
                # one.
                label)          printf 'Raspberry Pi 3/4/Zero 2 (64-bit)' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'rpi-firmware' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'rpi-bootloader' ;;
                # raspberrypi-bootloader/libraspberrypi-bin are Raspberry Pi OS
                # names, not Debian; these are the Debian packages that carry
                # start*.elf, the brcm NVRAM and the Bluetooth .hcd blobs.
                extra_pkgs)     printf 'raspi-firmware firmware-brcm80211 bluez-firmware' ;;
                # Every broadcom/*.dtb of linux-image-arm64 (trixie 6.12.113:
                # 9 files); bcm2837-rpi-2-b arrives with Debian 14 only.
                dtb_files)      printf 'broadcom/bcm2837-rpi-3-b.dtb broadcom/bcm2837-rpi-3-b-plus.dtb broadcom/bcm2837-rpi-3-a-plus.dtb broadcom/bcm2837-rpi-cm3-io3.dtb broadcom/bcm2837-rpi-zero-2-w.dtb broadcom/bcm2711-rpi-4-b.dtb broadcom/bcm2711-rpi-400.dtb broadcom/bcm2711-rpi-cm4-io.dtb broadcom/bcm2712-rpi-5-b.dtb' ;;
            esac
            ;;
        rpi-arm32)
            case "$_field" in
                arch)           printf 'arm32' ;;
                creator)        printf 'raspberry' ;;
                packages)       printf 'linux-image-armmp linux-headers-armmp raspi-firmware dosfstools rsync firmware-brcm80211 bluez-firmware' ;;
                label)          printf 'Raspberry Pi 1/2/Zero' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'rpi-firmware' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'rpi-bootloader' ;;
                extra_pkgs)     printf 'raspberrypi-bootloader libraspberrypi-bin' ;;
                dtb_files)      printf 'broadcom/bcm2708-rpi-zero.dtb broadcom/bcm2709-rpi-2-b.dtb broadcom/bcm2710-rpi-3-b.dtb' ;;
            esac
            ;;
        rockchip)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                # Debian u-boot-rockchip variants (one per board), all RK3399.
                # The firmware set below comes from the rockchip audit:
                # firmware-brcm80211 covers the Broadcom SDIO chips
                # (brcmfmac43455/43430), bluez-firmware the UART BT hcds
                # (BCM4345C5.hcd/BCM43430*.hcd), firmware-realtek the
                # rtw88/rtw89 cards and rtl8723/8821 SDIO parts (rtw88/,
                # rtl_bt/), and firmware-misc-nonfree rockchip/dptx.bin
                # (rockchipdrm) plus arm/mali/arch10.8/mali_csffw.bin (panthor,
                # RK3588). The same set applies to every RK3399 board in this
                # table. brcmfmac43456-sdio.bin (AP6256) is in Debian only in
                # raspi-firmware, whose postinst needs /boot/firmware mounted on
                # arm64; this image mounts boot at /boot, so it is not installed
                # here.
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-rockchip dosfstools rsync firmware-brcm80211 firmware-realtek firmware-misc-nonfree bluez-firmware' ;;
                # Debian u-boot-rockchip has no RK356x/RK3588 variant; claim
                # only the board the default (rock-pi-4-rk3399) boots.
                label)          printf 'Rockchip (RK3399 Rock Pi 4)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # Verified present in the built rootfs 2026-09-14.
                uboot_variant)  printf 'rock-pi-4-rk3399' ;;
                spl_blob)       printf 'idbloader.img' ;;
                uboot_blob)     printf 'u-boot.itb' ;;
                spl_offset_sectors) printf '64' ;;
                uboot_offset_sectors) printf '16384' ;;
                extra_pkgs)     printf 'u-boot-rockchip' ;;
                # U-Boot's fdtfile defaults to the 4A DTB; name the 4B one.
                boot_dtb)       printf 'rockchip/rk3399-rock-pi-4b.dtb' ;;
                # Orange Pi 3B and Rock 5B have no Debian U-Boot; add them
                # back when u-boot-rockchip gains a variant.
                dtb_files)      printf 'rockchip/rk3399-rock-pi-4b.dtb' ;;
                # Ship the whole rockchip/ DTB dir: extlinux writes
                # "fdtdir /dtbs/" and Debian U-Boot sets fdtfile with the
                # vendor prefix (strings of u-boot-rockchip 2025.01-3:
                # "fdtfile=rockchip/rk3399-rock-pi-4a.dtb"), so the loader
                # can resolve any family DTB, not just this list.
                dtb_all)        printf 'rockchip' ;;
            esac
            ;;
        # Every board below is a Debian u-boot-rockchip variant directory
        # (trixie: u-boot-rockchip 2025.01-3+deb13u1 ships exactly 11 of
        # them). Variant -> DTB is the dtb file inside the variant dir; the
        # offsets are the rockchip BootROM layout this package's idbloader
        # and u-boot.itb expect, as on the rockchip type above.
        rockpro64)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-rockchip dosfstools rsync firmware-brcm80211 firmware-realtek firmware-misc-nonfree bluez-firmware' ;;
                label)          printf 'Pine64 RockPro64 (RK3399)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                uboot_variant)  printf 'rockpro64-rk3399' ;;
                spl_blob)       printf 'idbloader.img' ;;
                uboot_blob)     printf 'u-boot.itb' ;;
                spl_offset_sectors) printf '64' ;;
                uboot_offset_sectors) printf '16384' ;;
                extra_pkgs)     printf 'u-boot-rockchip' ;;
                # v2.1 default (variant env: fdtfile=rockchip/rk3399-
                # rockpro64.dtb); v2.0 is a separate DTB per flash-kernel db.
                boot_dtb)       printf 'rockchip/rk3399-rockpro64.dtb' ;;
                dtb_files)      printf 'rockchip/rk3399-rockpro64.dtb rockchip/rk3399-rockpro64-v2.dtb' ;;
                dtb_all)        printf 'rockchip' ;;
            esac
            ;;
        pinebook-pro)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-rockchip dosfstools rsync firmware-brcm80211 firmware-realtek firmware-misc-nonfree bluez-firmware' ;;
                label)          printf 'PINE64 Pinebook Pro (RK3399)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                uboot_variant)  printf 'pinebook-pro-rk3399' ;;
                spl_blob)       printf 'idbloader.img' ;;
                uboot_blob)     printf 'u-boot.itb' ;;
                spl_offset_sectors) printf '64' ;;
                uboot_offset_sectors) printf '16384' ;;
                extra_pkgs)     printf 'u-boot-rockchip' ;;
                # /chosen stdout-path serial2:1500000n8 (ttyS2 default).
                boot_dtb)       printf 'rockchip/rk3399-pinebook-pro.dtb' ;;
                dtb_files)      printf 'rockchip/rk3399-pinebook-pro.dtb' ;;
                dtb_all)        printf 'rockchip' ;;
            esac
            ;;
        firefly-rk3399)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-rockchip dosfstools rsync firmware-brcm80211 firmware-realtek firmware-misc-nonfree bluez-firmware' ;;
                label)          printf 'Firefly-RK3399' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                uboot_variant)  printf 'firefly-rk3399' ;;
                spl_blob)       printf 'idbloader.img' ;;
                uboot_blob)     printf 'u-boot.itb' ;;
                spl_offset_sectors) printf '64' ;;
                uboot_offset_sectors) printf '16384' ;;
                extra_pkgs)     printf 'u-boot-rockchip' ;;
                boot_dtb)       printf 'rockchip/rk3399-firefly.dtb' ;;
                dtb_files)      printf 'rockchip/rk3399-firefly.dtb' ;;
                dtb_all)        printf 'rockchip' ;;
            esac
            ;;
        nanopc-t4)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-rockchip dosfstools rsync firmware-brcm80211 firmware-realtek firmware-misc-nonfree bluez-firmware' ;;
                label)          printf 'FriendlyElec NanoPC-T4 (RK3399)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                uboot_variant)  printf 'nanopc-t4-rk3399' ;;
                spl_blob)       printf 'idbloader.img' ;;
                uboot_blob)     printf 'u-boot.itb' ;;
                spl_offset_sectors) printf '64' ;;
                uboot_offset_sectors) printf '16384' ;;
                extra_pkgs)     printf 'u-boot-rockchip' ;;
                boot_dtb)       printf 'rockchip/rk3399-nanopc-t4.dtb' ;;
                dtb_files)      printf 'rockchip/rk3399-nanopc-t4.dtb' ;;
                dtb_all)        printf 'rockchip' ;;
            esac
            ;;
        nanopi-neo4)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-rockchip dosfstools rsync firmware-brcm80211 firmware-realtek firmware-misc-nonfree bluez-firmware' ;;
                label)          printf 'FriendlyElec NanoPi NEO4 (RK3399)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                uboot_variant)  printf 'nanopi-neo4-rk3399' ;;
                spl_blob)       printf 'idbloader.img' ;;
                uboot_blob)     printf 'u-boot.itb' ;;
                spl_offset_sectors) printf '64' ;;
                uboot_offset_sectors) printf '16384' ;;
                extra_pkgs)     printf 'u-boot-rockchip' ;;
                boot_dtb)       printf 'rockchip/rk3399-nanopi-neo4.dtb' ;;
                dtb_files)      printf 'rockchip/rk3399-nanopi-neo4.dtb' ;;
                dtb_all)        printf 'rockchip' ;;
            esac
            ;;
        roc-pc)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-rockchip dosfstools rsync firmware-brcm80211 firmware-realtek firmware-misc-nonfree bluez-firmware' ;;
                label)          printf 'Firefly ROC-RK3399-PC' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # Boots roc-pc; the -plus/-mezzanine DTBs differ, so the
                # variant only claims the plain ROC-RK3399-PC.
                uboot_variant)  printf 'roc-pc-rk3399' ;;
                spl_blob)       printf 'idbloader.img' ;;
                uboot_blob)     printf 'u-boot.itb' ;;
                spl_offset_sectors) printf '64' ;;
                uboot_offset_sectors) printf '16384' ;;
                extra_pkgs)     printf 'u-boot-rockchip' ;;
                boot_dtb)       printf 'rockchip/rk3399-roc-pc.dtb' ;;
                dtb_files)      printf 'rockchip/rk3399-roc-pc.dtb' ;;
                dtb_all)        printf 'rockchip' ;;
            esac
            ;;
        rock-4se)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-rockchip dosfstools rsync firmware-brcm80211 firmware-realtek firmware-misc-nonfree bluez-firmware' ;;
                label)          printf 'Radxa ROCK 4SE (RK3399-T)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                uboot_variant)  printf 'rock-4se-rk3399' ;;
                spl_blob)       printf 'idbloader.img' ;;
                uboot_blob)     printf 'u-boot.itb' ;;
                spl_offset_sectors) printf '64' ;;
                uboot_offset_sectors) printf '16384' ;;
                extra_pkgs)     printf 'u-boot-rockchip' ;;
                boot_dtb)       printf 'rockchip/rk3399-rock-4se.dtb' ;;
                dtb_files)      printf 'rockchip/rk3399-rock-4se.dtb' ;;
                dtb_all)        printf 'rockchip' ;;
            esac
            ;;
        puma-rk3399)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-rockchip dosfstools rsync firmware-brcm80211 firmware-realtek firmware-misc-nonfree bluez-firmware' ;;
                label)          printf 'Theobroma RK3399-Q7 Haikou evalkit' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                uboot_variant)  printf 'puma-rk3399' ;;
                spl_blob)       printf 'idbloader.img' ;;
                uboot_blob)     printf 'u-boot.itb' ;;
                spl_offset_sectors) printf '64' ;;
                uboot_offset_sectors) printf '16384' ;;
                extra_pkgs)     printf 'u-boot-rockchip' ;;
                # stdout-path serial0:115200n8: UART0, not the family default.
                console)        printf 'ttyS0,115200' ;;
                boot_dtb)       printf 'rockchip/rk3399-puma-haikou.dtb' ;;
                dtb_files)      printf 'rockchip/rk3399-puma-haikou.dtb' ;;
                dtb_all)        printf 'rockchip' ;;
            esac
            ;;
        # Category B: Debian ships no U-Boot for these two, but Debian's
        # own machine database (flash-kernel all.db) names them with a DTB
        # and a boot.scr, i.e. they boot through firmware already on the
        # board. The image therefore flashes nothing: no boot_dtb pin, so
        # extlinux's "fdtdir /dtbs/" + the board's own fdtfile pick the DTB.
        # dd overwrites sectors 0..8192 (4 MiB, no u-boot gap here), which
        # is where a factory loader on the same medium would sit: write
        # this image only when the board boots from SPI/eMMC elsewhere.
        rock-4c-plus)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                # Own-firmware category: same kernel and firmware, but no Debian
                # U-Boot to flash (bootloader='own-firmware' in this table).
                # rk3399-evb agrees.
                packages)       printf 'linux-image-arm64 linux-headers-arm64 dosfstools rsync firmware-brcm80211 firmware-realtek firmware-misc-nonfree bluez-firmware' ;;
                label)          printf 'Radxa ROCK 4C+ (RK3399, own firmware)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'extlinux' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'own-firmware' ;;
                uboot_variant)  printf '' ;;
                spl_blob)       printf '' ;;
                uboot_blob)     printf '' ;;
                extra_pkgs)     printf '' ;;
                dtb_files)      printf 'rockchip/rk3399-rock-4c-plus.dtb' ;;
                dtb_all)        printf 'rockchip' ;;
            esac
            ;;
        rk3399-evb)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 dosfstools rsync firmware-brcm80211 firmware-realtek firmware-misc-nonfree bluez-firmware' ;;
                label)          printf 'Rockchip RK3399 EVB (own firmware)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'extlinux' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'own-firmware' ;;
                uboot_variant)  printf '' ;;
                spl_blob)       printf '' ;;
                uboot_blob)     printf '' ;;
                extra_pkgs)     printf '' ;;
                # No stdout-path in this DTB: serial console stays the
                # family default (ttyS2,1500000), unverified.
                dtb_files)      printf 'rockchip/rk3399-evb.dtb' ;;
                dtb_all)        printf 'rockchip' ;;
            esac
            ;;
        allwinner)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-sunxi dosfstools rsync libgl1-mesa-dri' ;;
                # Only the A64 board the default u-boot-sunxi variant
                # (pine64_plus) boots; H6/H616 need variants not flashed.
                label)          printf 'Allwinner (A64 Pine64)' ;;
                # The SPL goes at sector 16, inside a GPT entry array; MBR
                # has nothing there (as on allwinner-h3).
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # Variant list verified against u-boot-sunxi 2025.01-3+deb13u1;
                # pine64_plus matches this board's sun50i-a64-pine64.dtb.
                uboot_variant)  printf 'pine64_plus' ;;
                # sunxi loads one combined blob at 8KiB; there is no separate
                # u-boot stage, and sector 65536 falls inside the boot partition.
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '16' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf 'u-boot-sunxi' ;;
                # The DTBs use UART0 at 115200. No boot_dtb: U-Boot picks one
                # through fdtfile.
                console)        printf 'ttyS0,115200' ;;
                # pine64_plus U-Boot asks for the -plus DTB by name; ship both.
                dtb_files)      printf 'allwinner/sun50i-a64-pine64.dtb allwinner/sun50i-a64-pine64-plus.dtb' ;;
            esac
            ;;
        allwinner-h3)
            case "$_field" in
                arch)           printf 'arm32' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-armmp u-boot-sunxi dosfstools rsync' ;;
                label)          printf 'Allwinner H2+/H3 (Orange Pi Zero/R1/One/PC)' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # sunxi loads one combined blob at 8KiB; no separate stage.
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '16' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf 'u-boot-sunxi' ;;
                dtb_files)      printf 'sun8i-h2-plus-orangepi-zero.dtb sun8i-h3-orangepi-one.dtb sun8i-h3-orangepi-pc.dtb' ;;
            esac
            ;;
        allwinner-olinuxino)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-sunxi dosfstools rsync' ;;
                # Olimex A64-OLinuxino; u-boot-sunxi ships this
                # variant, its default DTB is the board's own.
                label)          printf 'Allwinner A64 (Olimex OLinuxino)' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # sunxi loads one combined blob at 8KiB; no separate stage.
                # Variant list verified against u-boot-sunxi 2025.01-3+deb13u1.
                uboot_variant)  printf 'a64-olinuxino' ;;
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '16' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf 'u-boot-sunxi' ;;
                # /chosen stdout-path is serial0 (UART0) at 115200.
                console)        printf 'ttyS0,115200' ;;
                # Variant default DTB; fdtfile resolves it through fdtdir.
                dtb_files)      printf 'allwinner/sun50i-a64-olinuxino.dtb' ;;
            esac
            ;;
        allwinner-olinuxino-emmc)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-sunxi dosfstools rsync' ;;
                # Olimex A64-OLinuxino-eMMC; separate U-Boot
                # variant from the microSD-only carrier.
                label)          printf 'Allwinner A64 (Olimex OLinuxino eMMC)' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # sunxi loads one combined blob at 8KiB; no separate stage.
                # Variant list verified against u-boot-sunxi 2025.01-3+deb13u1.
                uboot_variant)  printf 'a64-olinuxino-emmc' ;;
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '16' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf 'u-boot-sunxi' ;;
                # /chosen stdout-path is serial0 (UART0) at 115200.
                console)        printf 'ttyS0,115200' ;;
                # Variant default DTB; fdtfile resolves it through fdtdir.
                dtb_files)      printf 'allwinner/sun50i-a64-olinuxino-emmc.dtb' ;;
            esac
            ;;
        allwinner-pine64-lts)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-sunxi dosfstools rsync' ;;
                # Pine64 LTS (A64/R18); the variant ships the LTS
                # DTB plus the plain Pine64 one.
                label)          printf 'Allwinner A64 (Pine64 LTS)' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # sunxi loads one combined blob at 8KiB; no separate stage.
                # Variant list verified against u-boot-sunxi 2025.01-3+deb13u1.
                uboot_variant)  printf 'pine64-lts' ;;
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '16' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf 'u-boot-sunxi' ;;
                # /chosen stdout-path is serial0 (UART0) at 115200.
                console)        printf 'ttyS0,115200' ;;
                # Variant default DTB; fdtfile resolves it through fdtdir.
                dtb_files)      printf 'allwinner/sun50i-a64-pine64-lts.dtb' ;;
            esac
            ;;
        allwinner-pinebook)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-sunxi dosfstools rsync firmware-realtek' ;;
                # Pinebook: DTB enables a Realtek 8723-class SDIO
                # WiFi + UART BT; firmware-realtek ships both blobs.
                label)          printf 'Allwinner A64 (Pine64 Pinebook)' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # sunxi loads one combined blob at 8KiB; no separate stage.
                # Variant list verified against u-boot-sunxi 2025.01-3+deb13u1.
                uboot_variant)  printf 'pinebook' ;;
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '16' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf 'u-boot-sunxi' ;;
                # /chosen stdout-path is serial0 (UART0) at 115200.
                console)        printf 'ttyS0,115200' ;;
                # Variant default DTB; fdtfile resolves it through fdtdir.
                dtb_files)      printf 'allwinner/sun50i-a64-pinebook.dtb' ;;
            esac
            ;;
        allwinner-pinephone)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-sunxi dosfstools rsync firmware-realtek' ;;
                # PinePhone: U-Boot's default DTB is the 1.2 one (OF_LIST
                # 1.1/1.2); ship every revision, fdtfile picks by name.
                label)          printf 'Allwinner A64 (Pine64 PinePhone)' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # sunxi loads one combined blob at 8KiB; no separate stage.
                # Variant list verified against u-boot-sunxi 2025.01-3+deb13u1.
                uboot_variant)  printf 'pinephone' ;;
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '16' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf 'u-boot-sunxi' ;;
                # /chosen stdout-path is serial0 (UART0) at 115200.
                console)        printf 'ttyS0,115200' ;;
                # Variant default DTB; fdtfile resolves it through fdtdir.
                dtb_files)      printf 'allwinner/sun50i-a64-pinephone-1.0.dtb allwinner/sun50i-a64-pinephone-1.1.dtb allwinner/sun50i-a64-pinephone-1.2.dtb' ;;
            esac
            ;;
        allwinner-pinetab)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-sunxi dosfstools rsync' ;;
                # PineTab: variant loads sun50i-a64-pinetab; the early
                # adopter panel DTB ships for manual selection.
                label)          printf 'Allwinner A64 (Pine64 PineTab)' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # sunxi loads one combined blob at 8KiB; no separate stage.
                # Variant list verified against u-boot-sunxi 2025.01-3+deb13u1.
                uboot_variant)  printf 'pinetab' ;;
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '16' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf 'u-boot-sunxi' ;;
                # /chosen stdout-path is serial0 (UART0) at 115200.
                console)        printf 'ttyS0,115200' ;;
                # Variant default DTB; fdtfile resolves it through fdtdir.
                dtb_files)      printf 'allwinner/sun50i-a64-pinetab.dtb allwinner/sun50i-a64-pinetab-early-adopter.dtb' ;;
            esac
            ;;
        allwinner-sopine)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-sunxi dosfstools rsync' ;;
                # SOPINE module on the baseboard; same DTB name as
                # the Debian variant directory.
                label)          printf 'Allwinner A64 (Pine64 SOPINE baseboard)' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # sunxi loads one combined blob at 8KiB; no separate stage.
                # Variant list verified against u-boot-sunxi 2025.01-3+deb13u1.
                uboot_variant)  printf 'sopine_baseboard' ;;
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '16' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf 'u-boot-sunxi' ;;
                # /chosen stdout-path is serial0 (UART0) at 115200.
                console)        printf 'ttyS0,115200' ;;
                # Variant default DTB; fdtfile resolves it through fdtdir.
                dtb_files)      printf 'allwinner/sun50i-a64-sopine-baseboard.dtb' ;;
            esac
            ;;
        allwinner-teres)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-sunxi dosfstools rsync' ;;
                # Olimex Teres-I open hardware laptop; DTB has no
                # wireless node, WiFi is a header option.
                label)          printf 'Allwinner A64 (Olimex Teres-I)' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # sunxi loads one combined blob at 8KiB; no separate stage.
                # Variant list verified against u-boot-sunxi 2025.01-3+deb13u1.
                uboot_variant)  printf 'teres_i' ;;
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '16' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf 'u-boot-sunxi' ;;
                # /chosen stdout-path is serial0 (UART0) at 115200.
                console)        printf 'ttyS0,115200' ;;
                # Variant default DTB; fdtfile resolves it through fdtdir.
                dtb_files)      printf 'allwinner/sun50i-a64-teres-i.dtb' ;;
            esac
            ;;
        allwinner-nanopi-neo2)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-sunxi dosfstools rsync' ;;
                # NanoPi NEO 2: wired only on the DTB (no SDIO WiFi
                # node), so no firmware package.
                label)          printf 'Allwinner H5 (FriendlyARM NanoPi NEO 2)' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # sunxi loads one combined blob at 8KiB; no separate stage.
                # Variant list verified against u-boot-sunxi 2025.01-3+deb13u1.
                uboot_variant)  printf 'nanopi_neo2' ;;
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '16' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf 'u-boot-sunxi' ;;
                # /chosen stdout-path is serial0 (UART0) at 115200.
                console)        printf 'ttyS0,115200' ;;
                # Variant default DTB; fdtfile resolves it through fdtdir.
                dtb_files)      printf 'allwinner/sun50i-h5-nanopi-neo2.dtb' ;;
            esac
            ;;
        allwinner-nanopi-neo-plus2)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-sunxi dosfstools rsync firmware-brcm80211' ;;
                # NEO Plus2: AP6212A SDIO WiFi (brcmfmac), blob in
                # Debian firmware-brcm80211; UART BT node not in DTB.
                label)          printf 'Allwinner H5 (FriendlyARM NanoPi NEO Plus2)' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # sunxi loads one combined blob at 8KiB; no separate stage.
                # Variant list verified against u-boot-sunxi 2025.01-3+deb13u1.
                uboot_variant)  printf 'nanopi_neo_plus2' ;;
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '16' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf 'u-boot-sunxi' ;;
                # /chosen stdout-path is serial0 (UART0) at 115200.
                console)        printf 'ttyS0,115200' ;;
                # Variant default DTB; fdtfile resolves it through fdtdir.
                dtb_files)      printf 'allwinner/sun50i-h5-nanopi-neo-plus2.dtb' ;;
            esac
            ;;
        allwinner-orangepi-zero-plus2)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-sunxi dosfstools rsync firmware-brcm80211' ;;
                # Orange Pi Zero Plus2 (H5): AP6212 SDIO WiFi, blob in
                # Debian firmware-brcm80211; UART BT node not in DTB.
                label)          printf 'Allwinner H5 (Orange Pi Zero Plus2)' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # sunxi loads one combined blob at 8KiB; no separate stage.
                # Variant list verified against u-boot-sunxi 2025.01-3+deb13u1.
                uboot_variant)  printf 'orangepi_zero_plus2' ;;
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '16' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf 'u-boot-sunxi' ;;
                # /chosen stdout-path is serial0 (UART0) at 115200.
                console)        printf 'ttyS0,115200' ;;
                # Variant default DTB; fdtfile resolves it through fdtdir.
                dtb_files)      printf 'allwinner/sun50i-h5-orangepi-zero-plus2.dtb' ;;
            esac
            ;;
        allwinner-orangepi-one-plus)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-arm64 linux-headers-arm64 u-boot-sunxi dosfstools rsync' ;;
                # Orange Pi One Plus: wired only on the DTB, so no
                # firmware package.
                label)          printf 'Allwinner H6 (Orange Pi One Plus)' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # sunxi loads one combined blob at 8KiB; no separate stage.
                # Variant list verified against u-boot-sunxi 2025.01-3+deb13u1.
                uboot_variant)  printf 'orangepi_one_plus' ;;
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '16' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf 'u-boot-sunxi' ;;
                # /chosen stdout-path is serial0 (UART0) at 115200.
                console)        printf 'ttyS0,115200' ;;
                # Variant default DTB; fdtfile resolves it through fdtdir.
                dtb_files)      printf 'allwinner/sun50i-h6-orangepi-one-plus.dtb' ;;
            esac
            ;;
        beagle)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                # firmware-ti-connectivity: the dtb's SDIO wlcore@2 (WL1807)
                # makes wl18xx.ko request ti-connectivity/wl18xx-fw-4.bin
                # (modinfo -F); dpkg-deb -c firmware-ti-connectivity_20250410-2
                # ships it.
                packages)       printf 'linux-image-arm64 u-boot-sitara-binaries dosfstools rsync firmware-ti-connectivity' ;;
                label)          printf 'BeaglePlay (AM62x)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # POSIX case executes the FIRST matching arm only; a second
                # uboot_variant assignment is dead code. Keep one value.
                # u-boot-sitara-binaries splits the k3 chain across two
                # variants: am62x_evm_r5 and am62x_evm_a53.
                uboot_variant)  printf 'am62x_evm_r5 am62x_evm_a53' ;;
                spl_offset_sectors) printf '1' ;;
                uboot_offset_sectors) printf '65536' ;;
                spl_blob)       printf 'tiboot3.bin' ;;
                uboot_blob)     printf 'u-boot.img' ;;
                extra_pkgs)     printf 'u-boot-sitara-binaries' ;;
                # DTB console is serial2; eMMC is mmc0, so the SD image's root
                # is mmcblk1p2.
                console)        printf 'ttyS2,115200' ;;
                rootdev)        printf '/dev/mmcblk1p2' ;;
                # Debian renamed the file: trixie ships ti/k3-am625-beagleplay.dtb
                # (flat ti/, no ti/k3/ subdir); the old path silently left the
                # image without its DTB.
                boot_dtb)       printf 'ti/k3-am625-beagleplay.dtb' ;;
                # AM62x SD BootROM FS mode loads tiboot3/tispl/u-boot.img
                # as files on the boot partition, not raw sectors. Debian's
                # u-boot-sitara-binaries ships u-boot-spl.bin + u-boot.img
                # (dpkg-deb -c), never tiboot3.bin/tispl.bin, so the build
                # needs the k3 chain in firmware/beagle/ (image.sh dies else).
                uboot_fat_files) printf '1' ;;
                # The two camera overlays ship next to the DTB for a manual
                # fdtoverlays: extlinux.conf has no overlay directive, so the
                # image cannot apply them itself.
                dtb_files)      printf 'ti/k3-am625-beagleplay.dtb ti/k3-am625-beagleplay-csi2-ov5640.dtbo ti/k3-am625-beagleplay-csi2-tevi-ov5640.dtbo' ;;
                # Whole ti/ dir (46 DTBs +31 overlays, 3.2 MB): the boot
                # partition then carries every k3 DTB and overlay, not just
                # the Play's list; boot_dtb still pins this board's DTB.
                dtb_all)        printf 'ti' ;;
            esac
            ;;
        # Category B (flash-kernel all.db names the machine with DTB +
        # boot.scr, Kernel-Flavors: arm64): boots through the firmware already
        # on the board, the image flashes nothing. TI's factory U-Boot sets no
        # fdtfile we can verify, so the DTB is pinned instead of left to fdtdir.
        # eMMC (mmc0, non-removable) probes before microSD (mmc1) per the DT
        # order, so the SD image's root is mmcblk1p2, as on BeaglePlay.
        beagleboneai64)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                # No DTB wireless/GPU nodes (M.2 Wi-Fi is a card, J721E has no
                # 3D GPU, MHDP/tidss need no firmware), so no firmware-* package
                # beyond what the image already carries.
                packages)       printf 'linux-image-arm64 dosfstools rsync' ;;
                label)          printf 'BeagleBoard.org BeagleBone AI-64 (J721E)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'extlinux' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'own-firmware' ;;
                uboot_variant)  printf '' ;;
                spl_blob)       printf '' ;;
                uboot_blob)     printf '' ;;
                extra_pkgs)     printf '' ;;
                # stdout-path serial2:115200n8 (k3-j721e-beagleboneai64.dtb).
                console)        printf 'ttyS2,115200' ;;
                rootdev)        printf '/dev/mmcblk1p2' ;;
                boot_dtb)       printf 'ti/k3-j721e-beagleboneai64.dtb' ;;
                dtb_all)        printf 'ti' ;;
                dtb_files)      printf 'ti/k3-j721e-beagleboneai64.dtb' ;;
            esac
            ;;
        beaglebone)
            case "$_field" in
                arch)           printf 'arm32' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-armmp u-boot-beaglebone dosfstools rsync' ;;
                label)          printf 'BeagleBone Black' ;;
                partition_fmt)  printf 'dos' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                spl_offset_sectors) printf '1' ;;
                uboot_offset_sectors) printf '65536' ;;
                extra_pkgs)     printf 'u-boot-beaglebone' ;;
                dtb_files)      printf 'am335x-boneblack.dtb am335x-bonegreen.dtb' ;;
            esac
            ;;
        nxp)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                # u-boot-imx is armhf-only. linux-headers-arm64: nexus-dkms'
                # preinst interlock refuses to unpack without a headers tree
                # under /usr/src (same as amlogic). firmware-brcm80211:
                # venice-gw74xx enables cypress,cyw4373-fmac and Debian ships
                # cyfmac4373-sdio.bin there (dpkg-deb -c, 20250410-2).
                packages)       printf 'linux-image-arm64 linux-headers-arm64 dosfstools rsync firmware-brcm80211' ;;
                # Only i.MX8M parts are arm64; i.MX6/7 are 32-bit and the
                # Debian DTB set for this image is imx8mq/imx8mp only.
                label)          printf 'NXP i.MX8M (8MQ/8MP)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # No arm64 Debian U-Boot here; flash.bin comes from firmware/nxp/.
                # The BootROM reads it at 0x8400 (sector 66).
                uboot_variant)  printf '' ;;
                spl_blob)       printf 'flash.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '66' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf '' ;;
                # Debian ships these under freescale/, not nxp/imx/. Every
                # Librem 5 revision has its own DTB; ship them so fdtfile can
                # select one (V\OS pins no boot_dtb, fdtdir picks by name).
                dtb_files)      printf 'freescale/imx8mq-librem5-devkit.dtb freescale/imx8mq-librem5-r2.dtb freescale/imx8mq-librem5-r3.dtb freescale/imx8mq-librem5-r4.dtb freescale/imx8mp-venice-gw74xx.dtb' ;;
                # Librem 5 / Venice debug UART is UART1 (serial0/ttymxc0).
                console)        printf 'ttyS0,115200' ;;
            esac
            ;;
        amlogic)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                # No Debian Amlogic U-Boot that can start the BootROM; fip.sh
                # builds the blob (see the amlogic entry above).
                # linux-headers-arm64 is load-bearing: nexus-dkms' preinst
                # interlock refuses to unpack without a headers tree under
                # /usr/src.
                # The arm64 base list carries no firmware-* packages at all; the
                # family DTBs name brcm,bcm4329-fmac (41 DTBs, SDIO WiFi
                # brcmfmac), brcm,bcm43438-bt (UART BT -> brcm/BCM*.hcd in
                # bluez-firmware), realtek,rtl8822cs-bt (6 DTBs ->
                # rtl_bt/rtl8822cs_* in firmware-realtek) and one qca9377-bt
                # (firmware-atheros qca/rampatch_*). meson-vdec (hardware video
                # decode) modinfo-requests meson/vdec/*.bin for
                # gxbb/gxl/gxm/g12a/sm1: all of them are in
                # firmware-misc-nonfree, which nothing installs yet.
                packages)       printf 'linux-image-arm64 linux-headers-arm64 dosfstools rsync firmware-brcm80211 firmware-realtek firmware-atheros firmware-misc-nonfree bluez-firmware' ;;
                # The FIP is built for ODROID-N2 only.
                label)          printf 'Amlogic (ODROID-N2)' ;;
                # The FIP is written from sector 1, over where GPT lives;
                # Amlogic SD images keep an MBR.
                partition_fmt)  printf 'msdos' ;;
                boot_style)     printf 'spl-uboot' ;;
                # uart_AO_A at 115200, per the DTB and Hardkernel U-Boot.
                console)        printf 'ttyS0,115200' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # Mainline u-boot only; the G12B BootROM requires the vendor
                # FIP-signed blob, assembled at build time by fip.sh from
                # hardkernel/u-boot (travis/odroidn2-189, 430749ab).
                uboot_variant)  printf 'odroid-n2' ;;
                # What Hardkernel's fip/Makefile produces and sd_fusing.sh
                # writes at sector 1.
                spl_blob)       printf 'u-boot.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '1' ;;
                uboot_offset_sectors) printf '0' ;;
                # Debian trixie does ship u-boot-amlogic-binaries (contrib),
                # but only the bl33 payload: u-boot.bin is u-boot-dtb.bin
                # (FDT appended, no BL1/BL2/FIP; checked byte-wise) and
                # doc/board/amlogic/*.rst feeds exactly that file to
                # build-fip.sh as bl33. No Debian package ships the signed
                # wrapper the BootROM loads, so staging it here would flash
                # an unbootable blob over fip.sh's; keep it out.
                extra_pkgs)     printf '' ;;
                fip_assemble)   printf '1' ;;
                boot_dtb)       printf 'amlogic/meson-g12b-odroid-n2.dtb' ;;
                # Every GXBB/GXL/GXM/G12A/G12B/SM1 DTB the Debian arm64
                # kernel ships (80 files; N2 first). image.sh writes
                # fdtdir /dtbs/ into extlinux, so a distro-boot U-Boot picks
                # by fdtfile; boot.ini stays pinned to boot_dtb (Hardkernel's
                # U-Boot has no extlinux).
                dtb_files)      printf '%s' \
                    'amlogic/meson-g12b-odroid-n2.dtb amlogic/meson-g12a-fbx8am-brcm.dtb amlogic/meson-g12a-fbx8am-realtek.dtb amlogic/meson-g12a-radxa-zero.dtb ' \
                    'amlogic/meson-g12a-sei510.dtb amlogic/meson-g12a-u200.dtb amlogic/meson-g12a-x96-max.dtb amlogic/meson-g12b-a311d-bananapi-m2s.dtb ' \
                    'amlogic/meson-g12b-a311d-khadas-vim3-ts050.dtb amlogic/meson-g12b-a311d-khadas-vim3.dtb amlogic/meson-g12b-a311d-libretech-cc.dtb amlogic/meson-g12b-bananapi-cm4-cm4io.dtb ' \
                    'amlogic/meson-g12b-bananapi-cm4-mnt-reform2.dtb amlogic/meson-g12b-dreambox-one.dtb amlogic/meson-g12b-dreambox-two.dtb amlogic/meson-g12b-gsking-x.dtb ' \
                    'amlogic/meson-g12b-gtking-pro.dtb amlogic/meson-g12b-gtking.dtb amlogic/meson-g12b-odroid-go-ultra.dtb amlogic/meson-g12b-odroid-n2-plus.dtb ' \
                    'amlogic/meson-g12b-odroid-n2l.dtb amlogic/meson-g12b-radxa-zero2.dtb amlogic/meson-g12b-s922x-bananapi-m2s.dtb amlogic/meson-g12b-s922x-khadas-vim3.dtb ' \
                    'amlogic/meson-g12b-ugoos-am6.dtb amlogic/meson-gxbb-kii-pro.dtb amlogic/meson-gxbb-nanopi-k2.dtb amlogic/meson-gxbb-nexbox-a95x.dtb ' \
                    'amlogic/meson-gxbb-odroidc2.dtb amlogic/meson-gxbb-p200.dtb amlogic/meson-gxbb-p201.dtb amlogic/meson-gxbb-vega-s95-meta.dtb ' \
                    'amlogic/meson-gxbb-vega-s95-pro.dtb amlogic/meson-gxbb-vega-s95-telos.dtb amlogic/meson-gxbb-wetek-hub.dtb amlogic/meson-gxbb-wetek-play2.dtb ' \
                    'amlogic/meson-gxl-s805x-libretech-ac.dtb amlogic/meson-gxl-s805x-p241.dtb amlogic/meson-gxl-s905d-libretech-pc.dtb amlogic/meson-gxl-s905d-mecool-kii-pro.dtb ' \
                    'amlogic/meson-gxl-s905d-p230.dtb amlogic/meson-gxl-s905d-p231.dtb amlogic/meson-gxl-s905d-phicomm-n1.dtb amlogic/meson-gxl-s905d-sml5442tw.dtb ' \
                    'amlogic/meson-gxl-s905d-vero4k-plus.dtb amlogic/meson-gxl-s905w-jethome-jethub-j80.dtb amlogic/meson-gxl-s905w-p281.dtb amlogic/meson-gxl-s905w-tx3-mini.dtb ' \
                    'amlogic/meson-gxl-s905x-hwacom-amazetv.dtb amlogic/meson-gxl-s905x-khadas-vim.dtb amlogic/meson-gxl-s905x-libretech-cc-v2.dtb amlogic/meson-gxl-s905x-libretech-cc.dtb ' \
                    'amlogic/meson-gxl-s905x-nexbox-a95x.dtb amlogic/meson-gxl-s905x-p212.dtb amlogic/meson-gxl-s905x-vero4k.dtb amlogic/meson-gxlx-s905l-p271.dtb ' \
                    'amlogic/meson-gxm-gt1-ultimate.dtb amlogic/meson-gxm-khadas-vim2.dtb amlogic/meson-gxm-mecool-kiii-pro.dtb amlogic/meson-gxm-minix-neo-u9h.dtb ' \
                    'amlogic/meson-gxm-nexbox-a1.dtb amlogic/meson-gxm-q200.dtb amlogic/meson-gxm-q201.dtb amlogic/meson-gxm-rbox-pro.dtb ' \
                    'amlogic/meson-gxm-s912-libretech-pc.dtb amlogic/meson-gxm-vega-s96.dtb amlogic/meson-gxm-wetek-core2.dtb amlogic/meson-sm1-a95xf3-air-gbit.dtb ' \
                    'amlogic/meson-sm1-a95xf3-air.dtb amlogic/meson-sm1-bananapi-m2-pro.dtb amlogic/meson-sm1-bananapi-m5.dtb amlogic/meson-sm1-h96-max.dtb ' \
                    'amlogic/meson-sm1-khadas-vim3l-ts050.dtb amlogic/meson-sm1-khadas-vim3l.dtb amlogic/meson-sm1-odroid-c4.dtb amlogic/meson-sm1-odroid-hc4.dtb ' \
                    'amlogic/meson-sm1-s905d3-libretech-cc.dtb amlogic/meson-sm1-sei610.dtb amlogic/meson-sm1-x96-air-gbit.dtb amlogic/meson-sm1-x96-air.dtb ' ;;
            esac
            ;;
        qcom)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                # u-boot-qcom ships the fastboot-flashable payload
                # (README.Debian: "fastboot flash boot
                # /usr/lib/u-boot/dragonboard410c/u-boot.bin"). firmware-atheros
                # covers the DTB-named radios: apq8096-db820c has
                # qcom,qca6174-bt + ath10k QCA6174, qcs6490-rb3gen2 has
                # qcom,wcn6750-wifi (ath11k, ath11k/WCN6750 in
                # firmware-atheros). The DB410c's own WLAN NV file (DTB
                # firmware-name qcom/apq8016/WCNSS_qcom_wlan_nv_sbc.bin) is not
                # in Debian.
                packages)       printf 'linux-image-arm64 linux-headers-arm64 dosfstools rsync u-boot-qcom firmware-atheros' ;;
                # DragonBoard 410c/820c and the 96Boards RB3 Gen2 (QCS6490),
                # the SBC-class boards Debian ships U-Boot variants for.
                label)          printf 'Qualcomm (DragonBoard 410c/820c, RB3 Gen2)' ;;
                partition_fmt)  printf 'gpt' ;;
                # Nothing is flashed at build time: u-boot-qcom's README.Debian
                # installs U-Boot once from a host with Debian's fastboot
                # ("fastboot flash boot .../u-boot.bin"), and the running
                # U-Boot does distro/extlinux boot (all three variants build
                # with CONFIG_BOOTMETH_EXTLINUX=y, CONFIG_BOOTCOMMAND=run
                # distro_bootcmd). image.sh's bootloader guard only fires for
                # bootloader=u-boot, so the image ships kernel+DTB+extlinux.
                boot_style)     printf 'extlinux' ;;
                bootloader)     printf 'fastboot-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                # apq8016-sbc DTB: sdhc_1 (mmc0) is non-removable 8-bit eMMC,
                # sdhc_2 (mmc1) has cd-gpios = the SD slot, so an SD image
                # roots at mmcblk1p2.
                rootdev)        printf '/dev/mmcblk1p2' ;;
                # chosen stdout-path = serial0 -> msm uart; the kernel ships
                # the ttyMSM console (strings on vmlinuz),
                # CONFIG_SERIAL_MSM_CONSOLE=y.
                console)        printf 'ttyMSM0,115200' ;;
                extra_pkgs)     printf 'u-boot-qcom' ;;
                # Each Debian variant's fdtfile default selects its own DTB;
                # ship all three so one SD card serves any of them.
                dtb_files)      printf 'qcom/apq8016-sbc.dtb qcom/apq8096-db820c.dtb qcom/qcs6490-rb3gen2.dtb' ;;
            esac
            ;;
        mvebu)
            case "$_field" in
                arch)           printf 'arm64' ;;
                creator)        printf 'uboot' ;;
                # No u-boot-mvebu: its u-boot.bin needs a TF-A wrapper
                # (README.marvell) and the board already carries U-Boot in SPI.
                packages)       printf 'linux-image-arm64 linux-headers-arm64 dosfstools rsync' ;;
                label)          printf 'Marvell (ESPRESSOBin A3720)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'extlinux' ;;
                # U-Boot is already in the board's SPI NOR (u-boot-mvebu's
                # README.marvell keeps its env in "SPI or eMMC" and
                # flash-kernel names all four ESPRESSOBin machines), so the
                # image only carries kernel+DTB+extlinux. Debian's
                # u-boot-mvebu u-boot.bin is not flashable standalone -
                # README.marvell: "should not be used as a stand-alone
                # image ... the ARM Trusted Firmware build process uses this
                # image to generate the flash image" - so bootloader stays
                # off "u-boot" and no Debian bootloader package is installed.
                bootloader)     printf 'spi-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                # chosen stdout-path = serial0:115200n8 (armada-3700-uart),
                # CONFIG_SERIAL_MVEBU_CONSOLE=y.
                console)        printf 'ttyS0,115200' ;;
                extra_pkgs)     printf '' ;;
                # The four ESPRESSOBin DTBs (v5/v7, SD/eMMC): the Debian
                # U-Boot variant embeds an fdtfile default for each of them
                # (strings on u-boot.bin).
                dtb_files)      printf 'marvell/armada-3720-espressobin.dtb marvell/armada-3720-espressobin-emmc.dtb marvell/armada-3720-espressobin-v7.dtb marvell/armada-3720-espressobin-v7-emmc.dtb' ;;
            esac
            ;;
        visionfive2)
            case "$_field" in
                arch)           printf 'riscv64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-riscv64 linux-headers-riscv64 u-boot-starfive dosfstools rsync' ;;
                label)          printf 'StarFive VisionFive 2 (JH7110)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # JH7110 boot chain, in the sectors the BootROM scans.
                uboot_variant)  printf 'starfive_visionfive2' ;;
                spl_blob)       printf 'u-boot-spl.bin.normal.out' ;;
                uboot_blob)     printf 'u-boot.itb' ;;
                spl_offset_sectors) printf '4096' ;;
                uboot_offset_sectors) printf '16384' ;;
                # SD boot finds SPL by partition type and u-boot.itb in p2
                # (u-boot-starfive README); QSPI boot ignores them.
                spl_type_guid)  printf '2E54B353-1271-4842-806F-E436D6AF6985' ;;
                uboot_type_guid) printf 'BC13C2FF-59E6-4262-A352-B275FD6F7172' ;;
                # UART0 at 115200, per the DTB and Debian U-Boot.
                console)        printf 'ttyS0,115200' ;;
                extra_pkgs)     printf 'u-boot-starfive' ;;
                # No boot_dtb: Debian's U-Boot picks the revision DTB itself
                # (visionfive2.rst: "Depending on the board version U-Boot set
                # variable $fdtfile to either ...v1.2a.dtb or ...v1.3b.dtb";
                # both paths sit in u-boot.bin), so fdtdir + $fdtfile resolves
                # it. An explicit fdt line would force v1.3b onto v1.2a boards.
                dtb_files)      printf 'starfive/jh7110-starfive-visionfive-2-v1.2a.dtb starfive/jh7110-starfive-visionfive-2-v1.3b.dtb' ;;
            esac
            ;;
        licheerv)
            case "$_field" in
                arch)           printf 'riscv64' ;;
                creator)        printf 'uboot' ;;
                packages)       printf 'linux-image-riscv64 linux-headers-riscv64 dosfstools rsync' ;;
                label)          printf 'Sipeed LicheeRV (D1)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # The D1 BROM also reads sector 256, clear of the GPT that
                # sector 16 overlaps. fip.sh builds the blob (no Debian one).
                spl_blob)       printf 'u-boot-sunxi-with-spl.bin' ;;
                uboot_blob)     printf '' ;;
                spl_offset_sectors) printf '256' ;;
                uboot_offset_sectors) printf '0' ;;
                extra_pkgs)     printf '' ;;
                fip_assemble)   printf '1' ;;
                # DTB stdout-path serial0:115200n8 (UART0 @ 115200).
                console)        printf 'ttyS0,115200' ;;
                boot_dtb)       printf 'allwinner/sun20i-d1-lichee-rv.dtb' ;;
                dtb_files)      printf 'allwinner/sun20i-d1-lichee-rv.dtb' ;;
            esac
            ;;
        sifive-unmatched)
            case "$_field" in
                arch)           printf 'riscv64' ;;
                creator)        printf 'uboot' ;;
                # Unmatched has no wireless radio, so no firmware-* package is
                # needed; the SPL/u-boot.itb chain comes from u-boot-sifive.
                packages)       printf 'linux-image-riscv64 linux-headers-riscv64 u-boot-sifive dosfstools rsync' ;;
                label)          printf 'SiFive HiFive Unmatched (FU740)' ;;
                partition_fmt)  printf 'gpt' ;;
                boot_style)     printf 'spl-uboot' ;;
                boot_size_mb)   printf '512' ;;
                root_fs)        printf 'ext4' ;;
                bootloader)     printf 'u-boot' ;;
                # README.Debian of u-boot-sifive: dd u-boot-spl.bin at
                # bs=4096 seek=5 (sector 40) and u-boot.itb at bs=4096
                # seek=261 (sector 2088), both below the 16 MiB partition
                # start, raw on the SD card (MSEL dip switches 1011).
                uboot_variant)  printf 'sifive_unmatched' ;;
                spl_blob)       printf 'u-boot-spl.bin' ;;
                uboot_blob)     printf 'u-boot.itb' ;;
                spl_offset_sectors) printf '40' ;;
                uboot_offset_sectors) printf '2088' ;;
                extra_pkgs)     printf 'u-boot-sifive' ;;
                # serial0 = serial@10010000 (dtb aliases); SiFive UART at
                # 115200, same default the Debian package doc boots with.
                console)        printf 'ttyS0,115200' ;;
                boot_dtb)       printf 'sifive/hifive-unmatched-a00.dtb' ;;
                dtb_files)      printf 'sifive/hifive-unmatched-a00.dtb' ;;
            esac
            ;;
    esac
}

board_list_types() {
    for _bt in $BOARD_TYPES; do
        printf '%s\n' "$_bt"
    done
}
