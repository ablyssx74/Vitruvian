#!/bin/sh

BOARD_TYPES="efi-generic raspberry rpi-arm32 rockchip allwinner allwinner-h3 beagle beaglebone nxp amlogic visionfive2 licheerv"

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
    esac
}

board_list_types() {
    for _bt in $BOARD_TYPES; do
        printf '%s\n' "$_bt"
    done
}
