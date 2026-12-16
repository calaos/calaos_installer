# Calaos Installer

[![CI Build](https://github.com/calaos/calaos_installer/actions/workflows/ci_build.yml/badge.svg)](https://github.com/calaos/calaos_installer/actions/workflows/ci_build.yml)
[![License: GPL v3+](https://img.shields.io/badge/license-GPL--3.0--or--later-blue.svg)](https://www.gnu.org/licenses/gpl-3.0)

The desktop configuration tool for [Calaos](https://www.calaos.fr), a free and open source
home automation platform.

Calaos Installer is where an installation is designed: you declare the rooms of the house,
the inputs and outputs wired to each of them, and the rules that tie them together. The
resulting configuration (`io.xml` + `rules.xml`) is what `calaos_server` runs on the
controller. The application can talk to the controller directly, so a configuration can be
downloaded, edited and sent back without leaving the tool.

It ships with **Calaos Machine Creator**, a companion application that writes Calaos OS
images to USB drives and SD cards.

---

## Features

**Configuration**

- Organise the installation into rooms, each holding its inputs and outputs
- Build automation rules from conditions and actions, with a graphical editor
- Scenarios, timers, time ranges and internal variables (bool / int / string)
- Lua scripting for conditions and actions that need more than the rule editor offers
- Printable reports of the installation, by room or by input/output

**Hardware**

- Connect to a Wago PLC, upload the Calaos program, update its firmware
  (750-841, 750-842, 750-849, 750-880, 750-881, 750-889), or flash a custom one
- DALI and DMX lighting configuration, including the DALI Master 647 CSV import and
  DMX4ALL addressing
- Auto-detection wizards for Squeezebox and Philips Hue
- Zigbee2MQTT device import

**Interfaces**

- Remote UI Editor: design touchscreen panel interfaces on a drag-and-drop grid
- Flash Remote UI firmware onto supported ESP32-P4 panels (Waveshare 86 Panel,
  Touch LCD 7" / 8" / 10.1"), see [`boards.json`](boards.json)

**Deployment**

- Download from and upload to a Calaos controller
- Write Calaos OS images to USB/SD media with Calaos Machine Creator

## Supported devices

| Family | Devices |
|---|---|
| Wago PLC | Digital in/out, analog in/out, temperature, shutters (simple and smart), DALI/DMX dimming and RGB |
| KNX | Switches, dimmers, RGB, shutters, analog and temperature, via `knxd` — also KNX/TP1 through a 750-849 |
| MQTT | Generic MQTT I/O and Zigbee2MQTT |
| Lighting | Philips Hue, OLA / DMX |
| Sensors | 1-Wire temperature, GPIO, ping |
| Shutters / windows | VELUX roller shutters and windows (rain sensor too) through a KLF 200 gateway |
| Cameras | Axis, Foscam, Planet, Reolink, Synology Surveillance Station, generic MJPEG |
| Audio / AV | Squeezebox, Roon, A/V receivers |
| Generic | HTTP/Web I/O, Wake-on-LAN |

## Installing

Prebuilt Windows installers, macOS application bundles and Flatpak bundles are published on
[calaos.fr](https://www.calaos.fr) and attached to the
[GitHub Releases](https://github.com/calaos/calaos_installer/releases), where prereleases
(`vX.Y.Z-dev.N`) are published too. Development builds for all three platforms are attached
as artifacts to every
[CI Build run](https://github.com/calaos/calaos_installer/actions/workflows/ci_build.yml).

To build it yourself, read on.

## Building from source

### Dependencies

- **Qt 6** (recommended) or Qt 5 — modules: `core gui network widgets xml printsupport
  quick qml quickwidgets quickcontrols2 serialport`, plus `core5compat` on Qt 6
- **KArchive** (KF6)
- Linux: `libdl`; Calaos Machine Creator additionally needs `libudev` and Qt DBus

Lua 5.1.4, the FTP client and a few other third-party pieces are vendored in-tree; nothing
else to install for them.

On Fedora:

```bash
sudo dnf install qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qttools-devel \
                 qt6-qt5compat-devel qt6-qtserialport-devel kf6-karchive-devel \
                 systemd-devel
```

On Debian/Ubuntu (package names vary between releases):

```bash
sudo apt install qt6-base-dev qt6-declarative-dev qt6-tools-dev qt6-tools-dev-tools \
                 qt6-5compat-dev qt6-serialport-dev libkf6archive-dev libudev-dev
```

### Build

```bash
mkdir -p build && cd build
qmake ../calaos_installer.pro
make -j$(nproc)
```

The binary lands in `build/calaos_installer`. Translations are compiled from `lang/*.ts` to
`.qm` automatically during the build.

Calaos Machine Creator builds separately:

```bash
mkdir -p build/machine_creator && cd build/machine_creator
qmake ../../machine_creator/machine_creator.pro
make -j$(nproc)
```

### Install (Linux)

`PREFIX` is read at qmake time and defaults to `/usr/local`:

```bash
qmake PREFIX=/usr ../calaos_installer.pro
make -j$(nproc)
sudo make install
```

This installs the binary, the `.desktop` entry, the AppStream metainfo and the icon.

## Repository layout

```
Calaos/          Core domain model (Room, IOBase, Rule, Condition, Action) — shared with calaos_server
src/             Application source
  common/        Shared utilities, vendored Lua
  ftp/           FTP client used to push firmware and files to the Wago PLC
  wizards/       Setup wizards (Philips Hue)
qml/             Remote UI Editor
data/            .ui forms, Qt resources, images, IO documentation
lang/            Translations — French, German, Spanish, Norwegian, Hindi, Polish, Russian
machine_creator/ Calaos Machine Creator (separate .pro)
tests/           Qt Test suites and the sample Calaos projects they read
scripts/         Build and release helpers
flatpak/         Flatpak manifest, desktop entry, AppStream metainfo
win32/ macos/    Platform packaging
```

## Contributing

Patches are welcome — open an issue or a pull request.

[`AGENTS.md`](AGENTS.md) documents the build, the code style and the project conventions in
detail; it is written for AI coding agents but is just as useful to a human contributor.
The short version: 4-space indentation, opening brace on its own line, `m_` prefix on
members, new-style `connect()`, `tr()` on every user-visible string, and new source files
must be registered in `calaos_installer.pro`.

Two things worth knowing before you start:

- `Calaos/` is shared with `calaos_server`. Changes there affect both, so tread carefully.
- Vendored code (Lua 5.1.4, `qftp`, drivelist, BLAKE2) should be left alone.

Unit tests (Qt Test) cover the io.xml / rules.xml reader and writer; run them with:

```bash
mkdir -p /tmp/installer_tests_build && cd /tmp/installer_tests_build
qmake6 <repo>/tests/tests.pro && make -j$(nproc)
QT_QPA_PLATFORM=offscreen make check
```

The GUI has no automated tests: verify UI changes by building and running the application.
Pull requests are built and tested by `.github/workflows/pr_ci.yml`.

### Releasing

Releases are published by the manual **Publish** workflow
(`.github/workflows/publish.yml`), run from `master` once **CI Build** is green on that
commit. Its `bump` input picks the next version from the last tag:

| `bump` | from `v4.8` (= `v4.8.0`) | from `v4.8.1-dev.2` | published to |
|---|---|---|---|
| `prerelease` | `v4.8.1-dev.0` | `v4.8.1-dev.3` | GitHub prerelease only |
| `patch` | `v4.8.1` | `v4.8.2` | GitHub Release and dl-direct `stable/` |
| `minor` | `v4.9.0` | `v4.9.0` | GitHub Release and dl-direct `stable/` |
| `major` | `v5.0.0` | `v5.0.0` | GitHub Release and dl-direct `stable/` |

Windows, macOS and Flatpak are built on the commit with that version injected (`REVISION`
for qmake, `RELEASE_VERSION` for the packaging scripts). The tag is created only when all
three builds succeed, then the files are uploaded and the GitHub Release is created. The
`build_release_*.yml` workflows cannot be run on their own. To preview the version (the
calculation reads the local tags, so fetch them first):

```bash
git fetch --tags
python3 scripts/release_version.py --bump patch
python3 -m unittest scripts/test_release_version.py
```

If a build fails, nothing is tagged or published: fix it and run Publish again, the version
stays the same. If the last job fails after creating the tag (dl-direct upload or GitHub
Release), the tag is left without a Release, and for a stable version some files may
already be on dl-direct. To finish it:

- use **Re-run failed jobs** on that run. It reuses the run's version and build artifacts,
  which are kept 7 days;
- or delete the tag (`git push --delete origin vX.Y.Z`) and run Publish again, which
  rebuilds the same version number. This is the only way once the artifacts have expired.

In both cases the stable files are uploaded to dl-direct again under the same names. Until
then, Publish (and "Re-run all jobs", which would compute the next version) refuses to run
on a commit that carries a release tag without a published GitHub Release.

### Translations

Strings are extracted with `lupdate` and compiled by the build. After adding or changing
translatable strings:

```bash
lupdate calaos_installer.pro
# then translate lang/calaos_installer_<lang>.ts with Qt Linguist
```

## Related projects

- [calaos_base](https://github.com/calaos/calaos_base) — `calaos_server`, the controller daemon that runs the configuration
- [calaos_wago](https://github.com/calaos/calaos_wago) — the CodeSys program this tool uploads to the Wago PLC
- [calaos_remote_ui](https://github.com/calaos/calaos_remote_ui) — firmware for the ESP32-P4 touchscreen panels
- [calaos-os](https://github.com/calaos/calaos-os) — the OS images Calaos Machine Creator writes
- [calaos_mobile](https://github.com/calaos/calaos_mobile) / [calaos-web-app](https://github.com/calaos/calaos-web-app) — end-user clients
- [calaos.fr](https://www.calaos.fr) — documentation, downloads and community

## License

GPL-3.0-or-later (see [LICENSE](LICENSE)). Copyright © Raoul Hecky and the Calaos contributors.
