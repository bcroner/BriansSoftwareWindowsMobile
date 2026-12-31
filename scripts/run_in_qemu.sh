#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 Brian Croner / Brians Software
# Starts an image from build_briansphone_rootfs.sh in a virtual phone.
#   scripts/run_in_qemu.sh [arm64|riscv64|amd64] [more qemu options]
set -euo pipefail
cd "$(dirname "$0")/.."
ARCH="${1:-arm64}"
shift || true
BASE="dist/BriansSoftwareWindowsMobile-${ARCH}"
[[ -f "$BASE.img" && -f "$BASE.vmlinuz" ]] || { echo "Build it first: sudo scripts/build_briansphone_rootfs.sh ${ARCH}" >&2; exit 1; }
case "$ARCH" in
    arm64) QEMU=(qemu-system-aarch64 -M virt -cpu max); CONSOLE=ttyAMA0 ;;
    riscv64) QEMU=(qemu-system-riscv64 -M virt); CONSOLE=ttyS0 ;;
    amd64) QEMU=(qemu-system-x86_64 -M q35 -cpu max -vga none); CONSOLE=ttyS0 ;;
    *) echo "Unknown machine type $ARCH" >&2; exit 2 ;;
esac
if [[ -w /dev/kvm ]] && { [[ "$ARCH" == amd64 && "$(uname -m)" == x86_64 ]] || [[ "$ARCH" == arm64 && "$(uname -m)" == aarch64 ]]; }; then QEMU+=(-accel kvm); fi
# Changes are thrown away when the window closes (snapshot=on).
exec "${QEMU[@]}" -m 2048 -smp 4 \
    -kernel "$BASE.vmlinuz" -initrd "$BASE.initrd" -append "root=/dev/vda rw console=tty0 console=${CONSOLE}" \
    -drive "file=$BASE.img,format=raw,if=virtio,snapshot=on" \
    -device virtio-gpu-pci,xres=720,yres=1440 -device qemu-xhci -device usb-tablet -device usb-kbd \
    -nic user,model=virtio-net-pci "$@"
