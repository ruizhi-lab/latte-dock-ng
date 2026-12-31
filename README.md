# <img src="logo.png" width="48"/> Latte Dock NG

> **Fork notice**: This is an unofficial fork of [KDE Latte Dock](https://github.com/KDE/latte-dock) maintained by Ruizhi Zhong, targeting **KDE Plasma 6.3+ on Wayland only**. Debian 13 (trixie) exercises the minimum supported Plasma series. X11 support has been intentionally removed.

Latte Dock NG is a Wayland-first dock for KDE Plasma 6.3+ that provides an elegant and intuitive experience for your tasks and widgets. It animates its contents using a parabolic zoom effect and stays out of the way when not needed.

**"Art in Coffee"**

Dock and Panel share a blueprint editor. Turn on the pencil to show widget
actions on hover, reorder widgets, or move the group boundaries on a Justify
Panel. Use the length arrows or scroll over the blueprint ruler to resize
the view. Add Latte Spacer from the widget explorer to space out widgets.
See the [handbook](docs/help/en/index.html) for controls and shortcuts.

Screenshots
===========

Classic dock style:

![](assets/screenshots/latte-dock-ng-screenshot.png)

Modern dock style:

![](assets/screenshots/latte-dock-ng-modern-screenshot.png)

Development
============

- This fork: https://github.com/ruizhi-lab/latte-dock-ng
- Release notes: `CHANGELOG.md`
- Upstream KDE repo: https://invent.kde.org/plasma/latte-dock
- GitHub mirror of upstream: https://github.com/KDE/latte-dock
- Bug reports for this fork: https://github.com/ruizhi-lab/latte-dock-ng/issues
- Bug reports for upstream: https://bugs.kde.org/enter_bug.cgi?product=lattedock


Installation
============

### Requirements

Run Latte Dock NG in a KDE Plasma 6.3 or newer Wayland session with Qt 6.7 or
newer and the KCMUtils, Kirigami and NewStuff QML modules.

Source builds use CMake 3.20 or newer, a C++20 compiler and KDE Frameworks
6.10 or newer. The [root CMake configuration](CMakeLists.txt) defines the
dependency floors and package checks. See the [installation guide](INSTALLATION.md)
for distribution-specific development packages.

### Repository installation (recommended)

Repositories provide package-manager upgrades and resolve dependencies automatically:

- **Fedora:** [Fedora COPR](https://copr.fedorainfracloud.org/coprs/ruizhi-lab/latte-dock-ng/).
- **Debian 13 / testing and Ubuntu 26.04:** [signed APT repository](https://ruizhi-lab.github.io/latte-dock-ng/).
- **Gentoo:** [ruizhi-overlay](https://github.com/ruizhi-lab/gentoo-overlay).
- **openSUSE Tumbleweed / Mageia Cauldron:** distribution-specific repositories on the COPR project page.
- **NixOS:** the project's flake and NixOS module.

See [`INSTALLATION.md`](INSTALLATION.md) for setup and upgrade commands.

### Binary packages (GitHub Releases)

Download packages for your distribution from
[GitHub Releases](https://github.com/ruizhi-lab/latte-dock-ng/releases):

- **Debian 13:** `latte-dock-ng_<ver>-1+deb13u1_amd64.deb`.
- **Debian testing:** `latte-dock-ng_<ver>-1_amd64.deb`.
- **Ubuntu 26.04:** `latte-dock-ng_<ver>-1ubuntu1_amd64.deb`.
- **Fedora / openSUSE Tumbleweed / Mageia Cauldron:** use the RPM named for your distribution.
- **Arch Linux:** `pkg.tar.zst`.

Match the package to your distribution and installed Plasma ABI. For a missing
`libPlasma.so.N` after an upgrade, see the [libplasma upgrade
procedure](INSTALLATION.md#upgrading-plasma-across-a-libplasma-soname-bump).
All release packages target amd64/x86_64. NixOS uses the flake instead of a
standalone release package. openSUSE Leap with Plasma 5 is unsupported.

### Building from source

See [`INSTALLATION.md`](INSTALLATION.md) for distribution-specific build
packages and installation commands. Repository and release-package installs
do not require development packages. Source `--system` install/uninstall scripts
refuse files owned by a package manager; use a user-prefix build for side-by-side
testing or upgrade through the package manager.

For the optional Liquid/Frosted glass shaders, see the [KWin glass effect
plugin](INSTALLATION.md#kwin-glass-effect-plugin) notes: user-prefix source
installs keep the plugin outside KWin's search paths by default, or you can pass
`install.sh --user --install-kwin-glass` to copy it into the system KWin plugin
directory atomically. Updating an already-loaded KWin effect binary requires
restarting the Plasma session. To try a source build alongside a system installation, see the
[user Debug installation](INSTALLATION.md#user-debug-installation).

Maintainer release procedures are in
[`docs/release-workflow.md`](docs/release-workflow.md).

## Run Latte Dock NG

Latte Dock NG is now ready to be used by executing
```
latte-dock-ng
```

or activating **Latte Dock NG** from the applications menu.


Contributors
============
- [Ruizhi Zhong](https://github.com/ruizhi-lab): Maintainer of this fork (Plasma 6.3+ / Wayland).
- [Varlesh](https://github.com/varlesh): Logos and Icons.
- Original Latte Dock authors and contributors: thank you for the upstream foundation.


License & Copyright
===================

**Current fork (Latte Dock NG):**
Copyright (C) 2024-2026 Ruizhi Zhong
Author & Contact: Ruizhi Zhong <ruizhi.zhong88@gmail.com>
Licensed under GNU General Public License 3.0 (GPL-3.0).

This project is based on the original Latte Dock by KDE contributors.
Special thanks to all original Latte Dock authors and contributors.

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

The full text of the GPL-3.0 license is available at: https://www.gnu.org/licenses/gpl-3.0.html
