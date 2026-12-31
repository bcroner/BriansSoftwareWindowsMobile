#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 Brian Croner / Brians Software
#
# Builds a Debian phone image that starts the shell on its screen.
#
#   sudo scripts/build_briansphone_rootfs.sh [arm64|riscv64|amd64] [suite] [size-mb]
#
# Settings, as environment variables:
#   BSWM_BIN     a bswm-shell already built for that machine; by default it is
#                compiled inside a build chroot of the same suite
#   BSWM_MIRROR  package mirror (default http://deb.debian.org/debian)
#   BSWM_KERNEL  kernel package, or "none" when the phone brings its own
#   BSWM_COMPONENTS  archive sections (default main)
#   BSWM_ROOT_PASSWORD  leave unset to keep the root account locked
#
# Other machine types than your own need qemu-user-static.
# Results, in dist/: an ext4 image, and the kernel and initrd beside it.

set -euo pipefail
cd "$(dirname "$0")/.."

ARCH="${1:-arm64}"
SUITE="${2:-trixie}"
SIZE_MB="${3:-4096}"
MIRROR="${BSWM_MIRROR:-http://deb.debian.org/debian}"
COMPONENTS="${BSWM_COMPONENTS:-main}"
OUT=dist
NAME="BriansSoftwareWindowsMobile-${ARCH}"
IMAGE="${OUT}/${NAME}.img"

case "$ARCH" in
    arm64) ELF_MACHINE=AArch64; KERNEL=linux-image-arm64 ;;
    riscv64) ELF_MACHINE=RISC-V; KERNEL=linux-image-riscv64 ;;
    amd64) ELF_MACHINE=X86-64; KERNEL=linux-image-amd64 ;;
    *) echo "Usage: $0 [arm64|riscv64|amd64] [suite] [size-mb]" >&2; exit 2 ;;
esac
KERNEL="${BSWM_KERNEL:-$KERNEL}"
[[ "$SIZE_MB" =~ ^[0-9]+$ ]] || { echo "The size must be a number of megabytes" >&2; exit 2; }
[[ "$(id -u)" == 0 ]] || { echo "Run this with sudo: it creates files owned by root" >&2; exit 1; }
for tool in mmdebstrap mkfs.ext4 readelf; do
    command -v "$tool" >/dev/null || { echo "Missing $tool. Install: mmdebstrap e2fsprogs binutils" >&2; exit 1; }
done

mkdir -p "$OUT"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
debootstrap() { mmdebstrap --architectures="$ARCH" --variant=apt --components="$COMPONENTS" "$@"; }

if [[ -n "${BSWM_BIN:-}" ]]; then
    cp "$BSWM_BIN" "$WORK/bswm-shell"
else
    [[ -f deps/BriansSoftwareNet/src/bs_net.c ]] || { echo "Run first: git submodule update --init" >&2; exit 1; }
    echo "==> Compiling the shell for ${ARCH}"
    mkdir "$WORK/src"
    tar -c --exclude=./dist --exclude='./build*' --exclude=./.git . | tar -x -C "$WORK/src"
    # shellcheck disable=SC2016 # mmdebstrap fills in $1, the chroot
    debootstrap --include=build-essential,cmake,ninja-build,pkgconf,git,ca-certificates,libsdl2-dev,libsdl2-mixer-dev,libsdl2-image-dev,libcurl4-openssl-dev,libsystemd-dev \
        --customize-hook="copy-in $WORK/src /" \
        --customize-hook='chroot "$1" sh -c "cmake -S /src -B /out -G Ninja -DBUILD_TESTING=OFF && ninja -C /out bswm-shell && strip /out/bswm-shell"' \
        --customize-hook="copy-out /out/bswm-shell $WORK" \
        "$SUITE" /dev/null "$MIRROR"
fi
readelf -h "$WORK/bswm-shell" | grep -q "Machine:.*${ELF_MACHINE}" || { echo "$WORK/bswm-shell is not built for ${ARCH}" >&2; exit 1; }

# ---- Files that go on the phone ----
O="$WORK/overlay"
mkdir -p "$O"/etc/systemd/system "$O"/etc/systemd/logind.conf.d "$O"/etc/polkit-1/rules.d "$O"/etc/udev/rules.d "$O"/usr/local/bin "$O"/usr/local/sbin "$O"/usr/share/bswm
install -m 0755 "$WORK/bswm-shell" "$O/usr/local/bin/bswm-shell"
install -m 0644 data/store.list "$O/usr/share/bswm/store.list"
echo briansphone > "$O/etc/hostname"
printf '127.0.0.1 localhost briansphone\n::1 localhost\n' > "$O/etc/hosts"
echo 'LABEL=BRIANSPHONE / ext4 defaults,noatime,errors=remount-ro 0 1' > "$O/etc/fstab"

cat > "$O/etc/systemd/system/bswm-shell.service" <<'UNIT'
[Unit]
Description=BriansSoftwareWindowsMobile shell
After=systemd-user-sessions.service systemd-logind.service ModemManager.service NetworkManager.service
Wants=ModemManager.service NetworkManager.service
Conflicts=getty@tty1.service

[Service]
User=phone
PAMName=login
TTYPath=/dev/tty1
StandardInput=tty
UtmpIdentifier=tty1
UtmpMode=user
WorkingDirectory=~
Environment=XDG_SESSION_TYPE=wayland
Environment=XDG_SESSION_CLASS=user
Environment=SDL_VIDEODRIVER=wayland
Environment=WLR_LIBINPUT_NO_DEVICES=1
# Machines without a GPU, such as virtual ones, draw in software.
Environment=WLR_RENDERER_ALLOW_SOFTWARE=1
ExecStart=/usr/bin/cage -s -- /usr/local/bin/bswm-shell --kiosk
Restart=always
RestartSec=1

[Install]
WantedBy=graphical.target
UNIT

# Pressing the power key locks the shell instead of turning the phone off.
printf '[Login]\nHandlePowerKey=ignore\nHandlePowerKeyLongPress=poweroff\n' > "$O/etc/systemd/logind.conf.d/bswm.conf"

# The screen and flash are writable by the shell's groups.
cat > "$O/etc/udev/rules.d/90-bswm.rules" <<'RULES'
SUBSYSTEM=="backlight", ACTION=="add", RUN+="/bin/chgrp video /sys%p/brightness /sys%p/bl_power", RUN+="/bin/chmod g+w /sys%p/brightness /sys%p/bl_power"
SUBSYSTEM=="leds", KERNEL=="*flash*|*torch*", ACTION=="add", RUN+="/bin/chgrp video /sys%p/brightness", RUN+="/bin/chmod g+w /sys%p/brightness"
RULES

# The shell's user may use the phone radio and Wi-Fi, and install only what the store lists.
cat > "$O/etc/polkit-1/rules.d/50-bswm.rules" <<'RULES'
polkit.addRule(function(action, subject) {
    if (subject.user != "phone") return;
    if (action.id.indexOf("org.freedesktop.ModemManager1.") == 0 || action.id.indexOf("org.freedesktop.NetworkManager.") == 0) return polkit.Result.YES;
    if (action.id == "org.freedesktop.systemd1.manage-units" && action.lookup("verb") == "start" && /^bswm-install@[a-z0-9.\-]+\.service$/.test(action.lookup("unit"))) return polkit.Result.YES;
});
RULES
cat > "$O/etc/systemd/system/bswm-install@.service" <<'UNIT'
[Unit]
Description=Install %I from the App Store

[Service]
Type=oneshot
ExecStart=/usr/local/sbin/bswm-install %i
UNIT
cat > "$O/usr/local/sbin/bswm-install" <<'HELPER'
#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 Brian Croner / Brians Software
# Installs one package, and only one that the store lists.
set -eu
[ $# -eq 1 ] || exit 2
awk -F'|' -v p="$1" '!/^#/ && $1 == p { found = 1 } END { exit !found }' /usr/share/bswm/store.list || { echo "$1 is not in the store" >&2; exit 1; }
export DEBIAN_FRONTEND=noninteractive
apt-get update -q
exec apt-get install -y -q --no-install-recommends -- "$1"
HELPER
chmod 0755 "$O/usr/local/sbin/bswm-install"

PACKAGES=systemd,systemd-sysv,systemd-timesyncd,udev,dbus,polkitd,libpam-systemd,login,procps,cage,modemmanager,network-manager,wpasupplicant,bluez,pipewire,pipewire-alsa,wireplumber,mobile-broadband-provider-info,fonts-noto-core,ca-certificates,tzdata,e2fsprogs,libsdl2-2.0-0,libsdl2-mixer-2.0-0,libsdl2-image-2.0-0,libcurl4,libsystemd0,libgl1-mesa-dri,seatd
[[ "$KERNEL" == none ]] || PACKAGES+=",${KERNEL},initramfs-tools"

echo "==> Building the ${ARCH} system (${SUITE})"
cat > "$WORK/setup.sh" <<'SETUP'
set -eu
useradd --create-home --shell /bin/bash phone
for g in video input render audio netdev plugdev bluetooth dialout; do getent group "$g" >/dev/null && usermod -aG "$g" phone || true; done
if [ -n "${BSWM_ROOT_PASSWORD:-}" ]; then echo "root:$BSWM_ROOT_PASSWORD" | chpasswd; else passwd -l root >/dev/null; fi
systemctl enable bswm-shell.service
systemctl disable seatd.service 2>/dev/null || true
systemctl set-default graphical.target
rm -f /etc/machine-id; : > /etc/machine-id
SETUP
debootstrap --include="$PACKAGES" \
    --customize-hook="sync-in $O /" \
    --customize-hook="chown -R root:root \"\$1/etc\" \"\$1/usr/local\"" \
    --customize-hook="chroot \"\$1\" sh -s < $WORK/setup.sh" \
    --customize-hook="mkdir -p $WORK/boot; cp \"\$1\"/boot/vmlinu* $WORK/boot/ 2>/dev/null || true; cp \"\$1\"/boot/initrd.img-* $WORK/boot/ 2>/dev/null || true" \
    "$SUITE" "$WORK/root" "$MIRROR"

echo "==> Writing ${IMAGE}"
rm -f "$IMAGE"
truncate -s "${SIZE_MB}M" "$IMAGE"
mkfs.ext4 -q -F -L BRIANSPHONE -d "$WORK/root" "$IMAGE"

if [[ "$KERNEL" != none ]]; then
    for k in "$WORK"/boot/vmlinu*; do [[ -f "$k" ]] && cp "$k" "$OUT/${NAME}.vmlinuz"; done
    for k in "$WORK"/boot/initrd.img-*; do [[ -f "$k" ]] && cp "$k" "$OUT/${NAME}.initrd"; done
    [[ -f "$OUT/${NAME}.vmlinuz" && -f "$OUT/${NAME}.initrd" ]] || { echo "The kernel files were not produced" >&2; exit 1; }
    echo "==> Done. Try it with: scripts/run_in_qemu.sh ${ARCH}"
else
    echo "==> Done. Start ${IMAGE} with your phone's own kernel and root=LABEL=BRIANSPHONE"
fi
