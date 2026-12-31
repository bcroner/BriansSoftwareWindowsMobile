#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 Brian Croner / Brians Software
# Usage: hal_test.sh MOCK TEST. Runs both on a D-Bus of their own.
set -eu
dir=$(mktemp -d)
mock='' bus=''
trap 'kill $mock $bus 2>/dev/null || true; rm -rf "$dir"' EXIT
cat > "$dir/bus.conf" <<XML
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-BUS Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><listen>unix:path=$dir/bus</listen><auth>EXTERNAL</auth>
<policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/><allow user="*"/></policy></busconfig>
XML
dbus-daemon --config-file="$dir/bus.conf" --nofork --nopidfile & bus=$!
DBUS_SYSTEM_BUS_ADDRESS="unix:path=$dir/bus"; export DBUS_SYSTEM_BUS_ADDRESS
for _ in 1 2 3 4 5 6 7 8 9 10; do [ -S "$dir/bus" ] && break; sleep 0.2; done
"$1" > "$dir/ready" & mock=$!
for _ in $(seq 50); do [ -s "$dir/ready" ] && break; sleep 0.1; done
[ -s "$dir/ready" ]
"$2"
