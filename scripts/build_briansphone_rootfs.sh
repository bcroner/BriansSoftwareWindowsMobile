#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 Brian Croner / Brians Software

set -euo pipefail

ARCH="${1:-arm64}"
SUITE="${2:-trixie}"
IMG_SIZE_MB="${3:-2048}"
OUT_DIR="dist"
ROOTFS_DIR="${OUT_DIR}/rootfs-${ARCH}"
IMG_FILE="${OUT_DIR}/BriansSoftwareWindowsMobile-${ARCH}.img"

if [[ "$ARCH" != "arm64" && "$ARCH" != "riscv64" ]]; then
    echo "Usage: $0 [arm64|riscv64] [debian-suite] [size-mb]"
    exit 1
fi

echo "==> Preparing clean-room BriansPhone rootfs for ${ARCH} (${SUITE})..."
mkdir -p "${OUT_DIR}"

if ! command -v mmdebstrap >/dev/null 2>&1; then
    echo "Note: mmdebstrap not installed on this host; generating systemd Wayland overlay in ${ROOTFS_DIR}..."
    mkdir -p "${ROOTFS_DIR}/etc/systemd/system" "${ROOTFS_DIR}/usr/local/bin"
else
    mmdebstrap --architectures="${ARCH}" --variant=minbase \
        --include=systemd,systemd-sysv,udev,dbus,cage,wayland-protocols,libsdl2-2.0-0,modemmanager,network-manager,bluez,pipewire-audio,fonts-noto-core,ca-certificates \
        "${SUITE}" "${ROOTFS_DIR}"
fi

cat << 'UNIT' > "${ROOTFS_DIR}/etc/systemd/system/bswm-shell.service"
[Unit]
Description=BriansSoftwareWindowsMobile Wayland Compositor & Shell
After=systemd-user-sessions.service dbus.service ModemManager.service NetworkManager.service
Wants=ModemManager.service NetworkManager.service

[Service]
Type=simple
User=root
Environment=XDG_RUNTIME_DIR=/run/user/0
Environment=SDL_VIDEODRIVER=wayland
Environment=WLR_LIBINPUT_NO_DEVICES=1
ExecStartPre=/bin/mkdir -p /run/user/0
ExecStartPre=/bin/chmod 0700 /run/user/0
ExecStart=/usr/bin/cage -s -- /usr/local/bin/bswm-shell
Restart=always
RestartSec=1

[Install]
WantedBy=graphical.target
UNIT

mkdir -p "${ROOTFS_DIR}/etc/systemd/system/graphical.target.wants"
ln -sf /etc/systemd/system/bswm-shell.service \
    "${ROOTFS_DIR}/etc/systemd/system/graphical.target.wants/bswm-shell.service"

if [[ -f "build/bswm-shell" ]] && [[ "$(uname -s)" == "Linux" ]]; then
    cp build/bswm-shell "${ROOTFS_DIR}/usr/local/bin/bswm-shell"
    chmod 0755 "${ROOTFS_DIR}/usr/local/bin/bswm-shell"
fi

if command -v mkfs.ext4 >/dev/null 2>&1 && [[ -d "${ROOTFS_DIR}/usr" ]]; then
    echo "==> Creating ${IMG_SIZE_MB}MB ext4 rootfs image at ${IMG_FILE}..."
    truncate -s "${IMG_SIZE_MB}M" "${IMG_FILE}"
    mkfs.ext4 -F -L "BRIANSPHONE" -d "${ROOTFS_DIR}" "${IMG_FILE}"
    echo "==> Bootable rootfs image ready: ${IMG_FILE}"
else
    echo "==> Generated Wayland/DRM-KMS systemd overlay in ${ROOTFS_DIR}."
fi
