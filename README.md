# BriansSoftwareWindowsMobile

A phone interface in the spirit of Live Tiles, written from scratch in C++20. It runs as an app on Linux and macOS, and as the whole screen of a Debian-based phone.

![Start screen, all apps, action center and phone](docs/screens.png)

## What works

| | |
|---|---|
| **Start** | Live tiles that show real calls, texts, mail and status. Hold a tile to move, resize or remove it. |
| **Shell** | Lock screen with an optional PIN, action center, all-apps list with a letter index, recent apps, on-screen keyboard, Continuum desktop mode |
| **Phone, Messaging** | Calls and texts through ModemManager, with a call log, missed-call alerts and saved conversations |
| **BriansWeb** | Text, headings, lists and links over http and https |
| **BriansMail** | Any IMAP and SMTP account, always encrypted in transit |
| **Word, Sheets, Slides** | Markdown and text documents, CSV sheets with formulas, Markdown slide decks. They save as you type. |
| **Everyday** | Alarms, timer and stopwatch, calculator, music, files, maps (OpenStreetMap), camera, terminal, settings |
| **App Store** | Installs a fixed list of Debian packages, which then appear in All apps |

## Build

```sh
git clone --recurse-submodules https://github.com/bcroner/BriansSoftwareWindowsMobile
cd BriansSoftwareWindowsMobile
```

Debian or Ubuntu:

```sh
sudo apt install cmake ninja-build pkgconf g++ git libsdl2-dev libsdl2-mixer-dev libsdl2-image-dev \
  libcurl4-openssl-dev libsystemd-dev fonts-noto-core
```

macOS:

```sh
brew install cmake ninja pkgconf sdl2 sdl2_mixer sdl2_image
```

Then:

```sh
cmake -B build -G Ninja
cmake --build build
ctest --test-dir build
./build/bswm-shell --simulate-radio
```

`--simulate-radio` stands in for a phone radio, so calls and texts can be tried on a computer; everything it does is marked as simulated. Without it, a computer with no modem says so. `--help` lists the other options.

On a computer, drag with the mouse as you would a finger. **L** locks, **E** edits the tiles, **Esc** goes back, and **F9** rings the simulated phone.

## Phone image

```sh
sudo apt install mmdebstrap e2fsprogs binutils qemu-user-static qemu-system
sudo scripts/build_briansphone_rootfs.sh arm64     # or riscv64, amd64
scripts/run_in_qemu.sh arm64
```

This writes an ext4 system image to `dist/`, with the kernel and initrd beside it. The image has no bootloader. A real handset needs its own kernel, device tree and bootloader: build with `BSWM_KERNEL=none` and start it with `root=LABEL=BRIANSPHONE`.

The shell runs as an ordinary user, `phone`. It may control the radios and ask for packages on the store's list, and nothing else that needs root. The root account is locked unless `BSWM_ROOT_PASSWORD` is set.

## BriansSoftwareNet

`--net-tap NAME` sends plain http through [BriansSoftwareNet](https://github.com/bcroner/BriansSoftwareNet), the project's own network stack, over a Linux TAP device. That stack has no TLS, so https always uses libcurl.

## Limits

- **Do not rely on it for emergency calls.** The lock screen can dial emergency numbers, but this has never been tried on a real network or certified.
- It has not been run on a physical phone yet. The radio code is tested against a mock ModemManager. Call audio, sleep and power saving depend on the handset.
- BriansWeb runs no scripts, shows no pictures and cannot fill in forms. The App Store offers full browsers.
- The camera reads YUYV video, as many USB cameras provide. Most phone cameras need libcamera, which is not supported.
- Texts are plain SMS: no picture messages and no group chats.
- The PIN keeps people out of the shell. It does not encrypt the phone, and it does not cover other programs that are open in their own window.
- BriansMail saves the password only if you choose to stay signed in, and then unencrypted in a file only your user can read.
- The terminal is line by line, so full-screen programs such as `vi` do not work in it.

## Source layout

| Folder | Contents |
|---|---|
| `src/core` | Logic with no screen: files, calculator, sheets, web pages, mail, alarms |
| `src/hal` | Radio, battery, screen and flash |
| `src/net` | Link to BriansSoftwareNet |
| `src/ui` | Widgets, keyboard, sound, pictures |
| `src/shell` | Start, lock screen, action center, app switching |
| `src/apps` | The sixteen apps |
| `tests` | Tests, with a mock modem, web and mail servers and network card |

## License

Copyright (C) 2026 Brian Croner / Brians Software.

This program is free software: you can redistribute it and/or modify it under the terms of the GNU Affero General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. It comes with no warranty. See [LICENSE](LICENSE).

It uses Dear ImGui (MIT), SDL2, SDL2_mixer and SDL2_image (zlib), libcurl (curl license) and libsystemd (LGPL-2.1-or-later). Map data is © OpenStreetMap contributors.
