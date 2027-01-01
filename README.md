# <img src="logo.png" width="48" align="left"/> Latte Dock NG

[![License: GPL v3](https://img.shields.io/badge/License-GPL%20v3-blue.svg)](https://www.gnu.org/licenses/gpl-3.0.html)
[![Plasma](https://img.shields.io/badge/KDE%20Plasma-6.3%2B%20Wayland-blue.svg)](https://kde.org/plasma-desktop/)

**"Art in Coffee"** — a Wayland-first dock and panel for KDE Plasma, with parabolic
zoom, a blueprint editor, and Liquid Glass / Frosted Glass backgrounds.

> **Fork notice:** Unofficial fork of [KDE Latte Dock](https://github.com/KDE/latte-dock),
> maintained by Ruizhi Zhong for **KDE Plasma 6.3+ on Wayland only**. Debian 13
> (trixie) exercises the minimum supported Plasma series. X11 support has been
> intentionally removed.

---

## Contents

- [Highlights](#highlights)
- [Screenshots](#screenshots)
- [Installation](#installation)
- [Build from source](#build-from-source)
- [Run Latte Dock NG](#run-latte-dock-ng)
- [Development](#development)
- [Contributors](#contributors)
- [License & Copyright](#license--copyright)

## Highlights

- **Dock and Panel** share one blueprint editor: click the pencil to show widget
  actions on hover, reorder widgets, or move group boundaries on a Justify Panel.
- **Three style presets** — `Classic`, `Modern`, and `Custom`: Classic and Modern
  apply preset values to shared options; Custom keeps your own settings.
- **Liquid Glass** (macOS 27 style) and **Frosted Glass** (macOS 15 style) materials
  for Dock and Panel, with native blur fallback when the optional KWin shader
  plugin is not installed.
- See the [offline handbook](docs/help/en/index.html) for all controls and shortcuts
  (open directly in a browser, or use **Help** in the Latte settings windows).

## Screenshots

| Classic | Modern |
| --- | --- |
| ![Classic dock style](assets/screenshots/latte-dock-ng-screenshot.png) | ![Modern dock style](assets/screenshots/latte-dock-ng-modern-screenshot.png) |

## Installation

Run Latte Dock NG in a **KDE Plasma 6.3+ Wayland** session with **Qt 6.7+** and the
KCMUtils, Kirigami, and NewStuff QML modules.

Full per-distribution commands, upgrade notes, and troubleshooting are in
[**INSTALLATION.md**](INSTALLATION.md).

### Package repositories (recommended)

Repositories resolve dependencies automatically and provide package-manager upgrades.

| Distribution | Method | Link |
| --- | --- | --- |
| Debian 13 / testing, Ubuntu 26.04 | Signed APT repository | [APT setup](INSTALLATION.md#debian-and-ubuntu) · [repo](https://ruizhi-lab.github.io/latte-dock-ng/) |
| Fedora 45+ | Fedora COPR | [Fedora setup](INSTALLATION.md#fedora-45) · [COPR](https://copr.fedorainfracloud.org/coprs/ruizhi-lab/latte-dock-ng/) |
| openSUSE Tumbleweed, Mageia Cauldron | COPR repositories | [COPR project](https://copr.fedorainfracloud.org/coprs/ruizhi-lab/latte-dock-ng/) |
| Gentoo | `ruizhi-overlay` | [Gentoo setup](INSTALLATION.md#gentoo) · [overlay](https://github.com/ruizhi-lab/gentoo-overlay) |
| NixOS | Flake and NixOS module | [NixOS setup](INSTALLATION.md#nixos) |

### GitHub Releases packages

Download native packages from [GitHub Releases](https://github.com/ruizhi-lab/latte-dock-ng/releases):

| Target | Package name |
| --- | --- |
| Debian 13 (stable) | `latte-dock-ng_<ver>-1+deb13u1_amd64.deb` |
| Debian testing | `latte-dock-ng_<ver>-1_amd64.deb` |
| Ubuntu 26.04 | `latte-dock-ng_<ver>-1ubuntu1_amd64.deb` |
| Fedora / openSUSE Tumbleweed / Mageia Cauldron | `.rpm` named for your distribution |
| Arch Linux | `pkg.tar.zst` |

- All release packages target **amd64 / x86_64**; NixOS uses the flake. openSUSE
  Leap with Plasma 5 is unsupported.
- Match the package to your distribution and Plasma ABI. After a Plasma
  `libplasma` soname bump, use the [libplasma upgrade
  procedure](INSTALLATION.md#upgrading-plasma-across-a-libplasma-soname-bump).

## Build from source

Requirements: CMake 3.20+, a C++20 compiler, Qt 6.7+, and KDE Frameworks 6.10+
(floors are defined in [`CMakeLists.txt`](CMakeLists.txt)). Repository and release
package installs do not need development packages.

See [`INSTALLATION.md`](INSTALLATION.md) for distro build dependencies, then run:

```bash
bash install.sh --user            # user install under ~/.local
sudo bash install.sh --system     # system-wide install under /usr
```

Notes:

- Source `--system` install/uninstall scripts refuse files owned by a package
  manager. Use `--user` for side-by-side testing.
- For full Liquid/Frosted glass shaders on a user install, pass
  `--install-kwin-glass` (`bash install.sh --user --install-kwin-glass`) and
  **restart the Plasma session** afterwards. See the [KWin glass plugin
  notes](INSTALLATION.md#kwin-glass-effect-plugin) and [User Debug
  installation](INSTALLATION.md#user-debug-installation).

## Run Latte Dock NG

```bash
latte-dock-ng
```

Or launch **Latte Dock NG** from the applications menu. Use `--replace` to replace
an already-running Latte instance.

## Development

- Fork repository: https://github.com/ruizhi-lab/latte-dock-ng
- Bug reports for this fork: https://github.com/ruizhi-lab/latte-dock-ng/issues
- Release notes: [`CHANGELOG.md`](CHANGELOG.md)
- Installation & scripts: [`INSTALLATION.md`](INSTALLATION.md)
- Testing guide: [`docs/development-testing-guide.md`](docs/development-testing-guide.md) · Release workflow: [`docs/release-workflow.md`](docs/release-workflow.md)
- Upstream: https://invent.kde.org/plasma/latte-dock (mirror: https://github.com/KDE/latte-dock)
- Upstream bug reports: https://bugs.kde.org/enter_bug.cgi?product=lattedock

## Contributors

- [Ruizhi Zhong](https://github.com/ruizhi-lab) — Maintainer of this fork (Plasma 6.3+ / Wayland).
- [Varlesh](https://github.com/varlesh) — Logos and icons.
- Original Latte Dock authors and KDE contributors — for the upstream foundation.

## License & Copyright

**Current fork (Latte Dock NG):**
Copyright (C) 2024-2026 Ruizhi Zhong
Author & contact: Ruizhi Zhong `<ruizhi.zhong88@gmail.com>`
Licensed under GNU General Public License 3.0 (GPL-3.0).

This project is based on the original Latte Dock by KDE contributors.

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License 3.0.

This program is distributed in the hope that it will be useful, but WITHOUT ANY
WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
PARTICULAR PURPOSE. See the [GNU General Public License](https://www.gnu.org/licenses/gpl-3.0.html)
for more details.
