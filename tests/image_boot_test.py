#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 Brian Croner / Brians Software
"""Boots the amd64 phone image and checks that the shell stays up.

Build the image with BSWM_ROOT_PASSWORD=test first. Usage: image_boot_test.py [seconds]"""
import pathlib, socket, subprocess, sys, tempfile, time

limit = float(sys.argv[1]) if len(sys.argv) > 1 else 300
root = pathlib.Path(__file__).resolve().parent.parent
path = tempfile.mkdtemp() + "/serial"
vm = subprocess.Popen([root / "scripts/run_in_qemu.sh", "amd64", "-display", "none", "-serial", f"unix:{path},server,nowait"])
log = b""


def read(until, seconds):
    global log
    seen, end = b"", time.time() + seconds
    while time.time() < end:
        if vm.poll() is not None: raise SystemExit("QEMU stopped")
        try: seen += line.recv(65536)
        except socket.timeout: pass
        if until in seen:
            log += seen
            return seen.decode(errors="replace")
    log += seen
    print(log.decode(errors="replace")[-6000:])
    raise SystemExit(f"Timed out waiting for {until!r}")


def run(command):
    line.sendall(command.encode() + b"; echo DO''NE\n")
    return read(b"DONE\r\n", 60)


try:
    line = socket.socket(socket.AF_UNIX)
    line.settimeout(1)
    for _ in range(50):
        try: line.connect(path); break
        except OSError: time.sleep(0.2)
    read(b"login: ", limit)
    line.sendall(b"root\n"); read(b"assword: ", 30)
    line.sendall(b"test\n"); read(b"# ", 60)
    time.sleep(20)
    state = run("export TERM=dumb SYSTEMD_PAGER=cat; systemctl show -p ActiveState -p NRestarts bswm-shell; ps -C bswm-shell -o user=,args=; systemctl --failed --no-legend")
    print(state)
    ok = "ActiveState=active" in state and "NRestarts=0" in state and "phone    /usr/local/bin/bswm-shell --kiosk" in state
    refused = run("runuser -u phone -- systemctl start bswm-install@openssh-server.service && echo ALLO''WED")
    if not ok or "ALLOWED" in refused:
        print(run("journalctl -b -u bswm-shell --no-pager | tail -40"), refused)
        raise SystemExit("The image did not come up as it should")
    print("The phone image boots into the shell.")
finally:
    vm.terminate()
