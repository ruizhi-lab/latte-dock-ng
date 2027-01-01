# Installation

> **Target platform:** KDE Plasma **6.3+ on Wayland**, **amd64 / x86\_64**.
> X11 and other architectures are unsupported. Source-build package names below
> use Qt 6 and KF6.

## Contents

- [Upgrading Plasma across a libplasma soname bump](#upgrading-plasma-across-a-libplasma-soname-bump)
- [Debian and Ubuntu](#debian-and-ubuntu)
- [Arch Linux](#arch-linux)
- [Gentoo](#gentoo)
- [Fedora (45+)](#fedora-45)
- [openSUSE Tumbleweed](#opensuse-tumbleweed)
- [Mageia Cauldron (Mageia 11 development)](#mageia-cauldron-mageia-11-development)
- [Building and Installing](#building-and-installing)
- [Uninstall](#uninstall)
- [NixOS](#nixos)
- [Docker Build Verification](#docker-build-verification)


- **Runtime vs. build dependencies:** package-manager and release-package installs
  resolve runtime dependencies automatically. Development packages below are only
  needed for source builds. KCMUtils, Kirigami and NewStuff QML modules are runtime
  requirements; Plasma Wayland Protocols supplies build-time XML only.
- **`libplasma` sonames:** Debian 13 (Plasma 6.3–6.5) ships `libPlasma.so.6`, Debian
  testing and Ubuntu 26.04 (Plasma 6.6) ship `.so.7`, and Plasma 6.8 (Fedora 45,
  openSUSE Tumbleweed, Arch) ships `.so.8`. Split runtime packages are named after
  that soname (`libplasma6`, `libplasma7`, openSUSE's `libPlasma8`).
- **Rebuild rule:** upstream bumps the soname on ABI-breaking Plasma cycles (6→7 in
  Plasma 6.6, 7→8 in Plasma 6.8), so Latte must be rebuilt for the installed Plasma;
  a binary built against one soname cannot load on another. Recovery steps are in
  [Upgrading Plasma across a libplasma soname bump](#upgrading-plasma-across-a-libplasma-soname-bump).

Frame-synchronized background blur during dock animations requires **Plasma
6.7.0 or newer** and **KDE Frameworks 6.24.0 or newer**. Plasma supplies the
compositor-side `ext-background-effect-v1` protocol and KWindowSystem supplies
the client side; both are required. Plasma 6.7 removed its legacy blur protocol,
so Frameworks 6.24 is also the minimum for background blur on Plasma 6.7.
These are runtime requirements only and do not raise Latte's source-build
dependency floors.

## Upgrading Plasma across a libplasma soname bump

A Latte package built for the previous `libplasma` soname cannot start against
the new libraries. Fedora, Mageia and openSUSE refuse the Plasma upgrade while
the old soname requirement is installed. Arch accepts the system upgrade because
its `libplasma` package has no soname provides, and the dock then fails at
startup with `libPlasma.so.7: cannot open shared object file`. A Fedora package
transaction can fail with:

```
Problem: conflicting requests
  - package latte-dock-ng-... requires libPlasma.so.7()(64bit), but none of the
    providers can be installed
```

Do not force that transaction and do not install packages from two Plasma
versions. Mixing Plasma 6.7 and 6.8 libraries produces a session that boots to a
black screen, because `plasmashell` and the session helpers abort on
mismatched symbols. Remove Latte, finish the Plasma upgrade, reboot, then
install the rebuilt package once it is published:

```bash
# Fedora and Mageia Cauldron (COPR)
sudo dnf remove latte-dock-ng
sudo dnf --refresh upgrade
sudo reboot
sudo dnf --refresh install latte-dock-ng

# openSUSE Tumbleweed (COPR)
sudo zypper remove latte-dock-ng
sudo zypper dup
sudo reboot
sudo zypper install latte-dock-ng

# Arch Linux (package from GitHub Releases)
sudo pacman -R latte-dock-ng
sudo pacman -Syu
sudo reboot
# Reinstall after a package rebuilt for the installed Plasma is published.
```

Fedora's package transaction also tries to satisfy the old requirement with an
older `libplasma` that was built against a Qt private API the installed Qt no
longer provides, so accepting a partial result leaves the system in that broken
mix. Debian and Ubuntu rename the runtime packages (`libplasma7` to
`libplasma8`) and perform the transition themselves; if `apt` reports an
unsatisfiable `libplasmaquick7` or `libplasma7` dependency, remove Latte with
`sudo apt remove latte-dock-ng`, run `sudo apt full-upgrade`, reboot, and
reinstall after the APT repository has a package built for the new soname.
After a Plasma soname bump, rebuild user-local installations with the same
build type and check the resulting binary for missing libraries:

```bash
ldd ~/.local/bin/latte-dock-ng                          # Release
ldd ~/.local/opt/latte-dock-ng-dev/bin/latte-dock-ng    # Debug
```
A distribution package install also leaves a preserved
`~/.config/autostart/org.kde.latte-dock.desktop` behind; if its `Exec=` still
points at the removed `/usr/bin/latte-dock-ng`, the user-local build will not
autostart. Delete that file or update its `Exec=` to
`~/.local/bin/latte-dock-ng`.
NixOS is unaffected because the flake links the Plasma libraries from its own
pinned nixpkgs; a system update and `nixos-rebuild` move both sides together.

## Debian and Ubuntu

Debian 13 (trixie) is the minimum supported release. The source-build instructions also apply to Debian testing, Ubuntu 26.04+ and Kubuntu/KDE Neon 26.04+.

The signed [Latte Dock NG APT repository](https://ruizhi-lab.github.io/latte-dock-ng/)
supports amd64. Add its signing key:

```bash
sudo install -d -m 0755 /etc/apt/keyrings
curl -fsSL https://ruizhi-lab.github.io/latte-dock-ng/latte-dock-ng-archive-keyring.gpg \
  | sudo tee /etc/apt/keyrings/latte-dock-ng.gpg >/dev/null
sudo chmod 0644 /etc/apt/keyrings/latte-dock-ng.gpg
```

Add **one** source line matching your OS release:

```bash
# Debian 13 (trixie)
echo 'deb [arch=amd64 signed-by=/etc/apt/keyrings/latte-dock-ng.gpg] https://ruizhi-lab.github.io/latte-dock-ng trixie main' \
  | sudo tee /etc/apt/sources.list.d/latte-dock-ng.list

# OR Debian testing
echo 'deb [arch=amd64 signed-by=/etc/apt/keyrings/latte-dock-ng.gpg] https://ruizhi-lab.github.io/latte-dock-ng testing main' \
  | sudo tee /etc/apt/sources.list.d/latte-dock-ng.list

# OR Ubuntu 26.04+
echo 'deb [arch=amd64 signed-by=/etc/apt/keyrings/latte-dock-ng.gpg] https://ruizhi-lab.github.io/latte-dock-ng ubuntu main' \
  | sudo tee /etc/apt/sources.list.d/latte-dock-ng.list
```

Then install or upgrade:

```bash
sudo apt update
sudo apt install latte-dock-ng
```

The Ubuntu suite uses the package built and install-checked on Ubuntu 26.04.
Do not add multiple suites to one system. See
[`docs/debian-apt-repository.md`](docs/debian-apt-repository.md) for maintainer details.

Alternatively, download a prebuilt `.deb` from
[GitHub Releases](https://github.com/ruizhi-lab/latte-dock-ng/releases).
Choose the package matching your distribution:

```bash
# Debian testing
sudo apt install ./latte-dock-ng_<ver>-1_amd64.deb
# Debian 13 (stable)
sudo apt install ./latte-dock-ng_<ver>-1+deb13u1_amd64.deb
# Ubuntu 26.04
sudo apt install ./latte-dock-ng_<ver>-1ubuntu1_amd64.deb
```

To build from source instead, install the build dependencies and runtime QML modules:

```bash
sudo apt install \
  cmake extra-cmake-modules \
  qt6-base-dev qt6-base-dev-tools qt6-declarative-dev qt6-declarative-private-dev qt6-wayland-dev \
  libplasma-dev libplasmaactivities-dev libplasmaactivitiesstats-dev plasma-workspace-dev kwayland-dev \
  libkf6config-dev libkf6coreaddons-dev libkf6guiaddons-dev libkf6dbusaddons-dev \
  libkf6declarative-dev libkf6itemmodels-dev libkf6xmlgui-dev libkf6iconthemes-dev \
  libkf6kio-dev libkf6i18n-dev libkf6notifications-dev \
  libkf6newstuff-dev libkf6archive-dev libkf6globalaccel-dev \
  libkf6crash-dev libkf6windowsystem-dev libkf6package-dev libkf6svg-dev \
  plasma-wayland-protocols libwayland-dev \
  liblayershellqtinterface-dev \
  qml6-module-org-kde-kirigami qml6-module-org-kde-kcmutils qml6-module-org-kde-newstuff \
  gettext build-essential git pkgconf
```

The APT repository and release packages install these QML modules as dependencies.

## Arch Linux

```bash
sudo pacman -Syu
sudo pacman -S \
  cmake extra-cmake-modules \
  qt6-base qt6-declarative qt6-wayland \
  libplasma plasma-activities plasma-activities-stats plasma-workspace kwayland \
  kconfig kcoreaddons kguiaddons kdbusaddons kservice kcmutils kirigami kpipewire \
  kdeclarative kitemmodels kxmlgui kiconthemes kio ki18n knotifications \
  knewstuff karchive kpackage kglobalaccel kcrash kwindowsystem ksvg \
  plasma-wayland-protocols wayland \
  layer-shell-qt \
  gcc make gettext git pkgconf
```

`pacman` does not rebuild installed packages when Plasma changes the
`libplasma` soname, so after a Plasma ABI bump an older Latte package stops
starting with `libPlasma.so.7: cannot open shared object file`. Reinstall (or
rebuild with `docker/package-arch.sh`) once a package built for the new Plasma
is published. See [Upgrading Plasma across a libplasma soname
bump](#upgrading-plasma-across-a-libplasma-soname-bump).

## Gentoo

Install or upgrade from the personal overlay:

```bash
sudo eselect repository add ruizhi-overlay git https://github.com/ruizhi-lab/gentoo-overlay.git
sudo emaint sync -r ruizhi-overlay
sudo emerge -av kde-misc/latte-dock-ng
```

If files under `/usr` were previously edited or overwritten manually, force a
clean reinstall to restore all package-tracked files:

```bash
sudo emerge -1 kde-misc/latte-dock-ng
```

## Fedora (45+)

Install the prebuilt package from Fedora COPR:

```bash
sudo dnf copr enable ruizhi-lab/latte-dock-ng
sudo dnf install latte-dock-ng

# Upgrade all packages and refresh repository metadata
sudo dnf update --refresh
```

Restart Latte after upgrading to run the new binary. `--refresh` avoids using
cached repository metadata that predates a new COPR release. If the transaction
reports `libPlasma.so.N` or `libPlasmaQuick.so.N` as unsatisfiable, follow
[Upgrading Plasma across a libplasma soname
bump](#upgrading-plasma-across-a-libplasma-soname-bump) instead of forcing it.

To build from source instead, install these dependencies:

```bash
sudo dnf install \
  cmake extra-cmake-modules \
  qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtwayland-devel \
  kf6-plasma-devel plasma-activities-devel plasma-activities-stats-devel plasma-workspace-devel kwayland-devel \
  kf6-kconfig-devel kf6-kcoreaddons-devel kf6-kguiaddons-devel kf6-kdbusaddons-devel \
  kf6-kservice-devel kf6-kcmutils kf6-kirigami kf6-knewstuff kpipewire-devel \
  kf6-kdeclarative-devel kf6-kitemmodels-devel kf6-kxmlgui-devel kf6-kiconthemes-devel \
  kf6-kio-devel kf6-ki18n-devel kf6-knotifications-devel \
  kf6-knewstuff-devel kf6-karchive-devel kf6-kglobalaccel-devel \
  kf6-kcrash-devel kf6-kwindowsystem-devel kf6-kpackage-devel kf6-ksvg-devel \
  plasma-wayland-protocols-devel wayland-devel \
  layer-shell-qt-devel \
  gcc-c++ make gettext git pkgconf-pkg-config
```

## openSUSE Tumbleweed

Install from the `ruizhi-lab/latte-dock-ng` COPR repository. Follow the
openSUSE-specific repository instructions shown on the
[COPR project page](https://copr.fedorainfracloud.org/coprs/ruizhi-lab/latte-dock-ng/).

Use COPR on Tumbleweed x86_64 only; openSUSE Leap with Plasma 5 is unsupported.
If `zypper dup` reports an unsatisfiable `libPlasma.so.7`, follow [Upgrading
Plasma across a libplasma soname
bump](#upgrading-plasma-across-a-libplasma-soname-bump).
To build from source instead, install these dependencies:

```bash
sudo zypper install \
  cmake extra-cmake-modules \
  qt6-base-devel qt6-declarative-devel qt6-wayland-devel \
  libplasma6-devel plasma6-activities-devel plasma6-activities-stats-devel plasma6-workspace-devel kwayland6-devel \
  kf6-kconfig-devel kf6-kcoreaddons-devel kf6-kguiaddons-devel kf6-kdbusaddons-devel \
  kf6-kservice-devel kf6-kcmutils kf6-kirigami kf6-knewstuff \
  kf6-kdeclarative-devel kf6-kitemmodels-devel kf6-kxmlgui-devel kf6-kiconthemes-devel \
  kf6-kio-devel kf6-ki18n-devel kf6-knotifications-devel \
  kf6-knewstuff-devel kf6-karchive-devel kf6-kglobalaccel-devel \
  kf6-kcrash-devel kf6-kwindowsystem-devel kf6-kpackage-devel kf6-ksvg-devel \
  plasma-wayland-protocols wayland-devel \
  layer-shell-qt6-devel \
  gcc-c++ make gettext git pkgconf
```

## Mageia Cauldron (Mageia 11 development)

Install from the `ruizhi-lab/latte-dock-ng` COPR repository using the
Mageia-specific repository instructions shown on the
[COPR project page](https://copr.fedorainfracloud.org/coprs/ruizhi-lab/latte-dock-ng/).
The Mageia build target is Cauldron, and COPR packages must be rebuilt after a
Plasma change of the `libplasma` soname, as described in [Upgrading Plasma
across a libplasma soname
bump](#upgrading-plasma-across-a-libplasma-soname-bump). Confirm its latest
build succeeded before installing. Alternatively, download the Mageia RPM from
[GitHub Releases](https://github.com/ruizhi-lab/latte-dock-ng/releases). Do not
use the Fedora or openSUSE RPM. For a source build, install:

```bash
sudo dnf install \
  cmake extra-cmake-modules \
  qtbase6-common-devel lib64qt6base6-devel \
  lib64qt6qml-devel lib64qt6quick-devel lib64qt6quickwidgets-devel \
  lib64qt6wayland-devel lib64qt6waylandclient-devel \
  lib64plasma-devel lib64plasmaactivities-devel lib64plasmaactivitiesstats-devel \
  lib64plasma-workspace-devel lib64kwayland-devel \
  lib64kf6config-devel lib64kf6coreaddons-devel lib64kf6guiaddons-devel lib64kf6dbusaddons-devel \
  lib64kf6kcmutils6 lib64kirigami6 lib64kf6newstuffcore6 \
  lib64kf6declarative-devel lib64kf6itemmodels-devel lib64kf6xmlgui-devel lib64kf6iconthemes-devel \
  lib64kf6kio-devel lib64kf6i18n-devel lib64kf6notifications-devel \
  lib64kf6newstuff-devel lib64kf6archive-devel lib64kf6globalaccel-devel \
  lib64kf6crash-devel lib64kf6windowsystem-devel lib64kf6package-devel lib64kf6svg-devel \
  plasma-wayland-protocols-devel lib64wayland-devel lib64glvnd-devel \
  lib64layer-shell-qt-devel \
  gcc-c++ make gettext git pkgconf-pkg-config
```

## Building and Installing

**Recommended: use the install script.** It caps parallel compilation using
available memory, CPU count, and cgroup v2 resource limits:

```bash
git clone https://github.com/ruizhi-lab/latte-dock-ng.git
cd latte-dock-ng
bash install.sh --user          # user install under ~/.local
# or, for a system-wide source install into /usr:
sudo bash install.sh --system
```

Plain `bash install.sh` also auto-selects `~/.local` for non-root callers and
`/usr` when run as root. A user Release install puts the executable at
`~/.local/bin/latte-dock-ng` (add `~/.local/bin` to `PATH` or run
`~/.local/bin/latte-dock-ng --replace`).

The install script automatically:
- Installs to the user prefix (`--user`, `~/.local` Release or the isolated Debug prefix) or system prefix (`--system`, `/usr`)
- Removes obsolete files on clean upgrades and clears caches after publication
- Refuses `--system` installation or uninstallation over files owned by a package manager, and refuses source `--system` uninstall while a distribution package manages Latte

### Memory limits and OOM

Compiling C++ with many parallel jobs can consume 1-2 GiB per job. On machines with
limited RAM (VMs, single-board computers), cap the parallelism:

```bash
bash install.sh --jobs 1    # safest, slowest
bash install.sh --jobs 2    # good for 4 GiB VMs
```

### Manual build (not recommended)

If you prefer to build manually:

```bash
git clone https://github.com/ruizhi-lab/latte-dock-ng.git
cd latte-dock-ng
mkdir build && cd build
cmake .. -DCMAKE_INSTALL_PREFIX=/usr
cmake --build . --parallel $(nproc)   # may OOM on small systems
sudo cmake --install .
```

Source installations under `/usr` require any package-managed Latte Dock NG
installation to be removed using its package manager first. Source installs
under the user prefix can coexist with a system package. Do not manually copy
compiled binaries or QML files into a package-managed `/usr` to upgrade or test
a build: package ownership/checksum databases no longer match, and KWin keeps
running its cached effect binary. If that happened, reinstall the distribution
package to restore every tracked file cleanly:

```bash
# Gentoo (from ruizhi-overlay or Portage tree)
sudo emerge -1 kde-misc/latte-dock-ng
# Debian / Ubuntu (package available from configured APT sources)
sudo apt install --reinstall latte-dock-ng
# Fedora / Mageia
sudo dnf reinstall latte-dock-ng
# openSUSE
sudo zypper reinstall latte-dock-ng
# Arch
sudo pacman -S latte-dock-ng
```

### KWin glass effect plugin

The optional `latteliquidglass` KWin compositor effect is built when KWin
development headers are found. It renders the full shader backgrounds for
**Glass material** `Liquid Glass` and `Frosted Glass` and stays disabled in KWin
until a glass material is selected. KWin loads C++ effects only from its system
plugin directory (`$(qtpaths6 --query QT_INSTALL_PLUGINS)/kwin/effects/plugins`).

- `install.sh --system` places the plugin in KWin's system plugin directory
  (verify the install prefix/libdir match that directory).
- `install.sh --user` (both `~/.local` Release and Debug prefix) by default keeps
  the plugin inside the user prefix, outside KWin's search paths. Liquid Glass
  and Frosted Glass then use native blur fallback until you copy the plugin.
  By default the script prints the manual `sudo install -Dm755 ...` command and
  reminds you to restart the Plasma session afterwards; if an existing system
  plugin binary differs from the new build, it also warns about that mismatch.
- For a user source install, `install.sh --user --install-kwin-glass` copies the
  freshly built `latteliquidglass.so` directly into the system KWin plugin
  directory for you (asking `sudo` when run as non-root). It checks package
  ownership and refuses to overwrite a package-managed file, unloads a running
  `latteliquidglass` effect first, and writes via a temporary file plus atomic
  rename so a loaded KWin binary is never corrupted in place.
- KWin caches loaded effect libraries by path in the running process: after
  installing or replacing `latteliquidglass.so` system-wide (including with
  `--install-kwin-glass`, `sudo install` or a package upgrade), **restart the
  Plasma session** (log out and back in, or restart KWin appropriately) so KWin
  loads the new binary. For QML-only updates, restarting Latte is enough.
- Source uninstalls best-effort unload a running `latteliquidglass` effect
  (`--dry-run` never touches a running KWin). System source uninstalls
  (`uninstall.sh --system`) check package ownership before removal and clean
  `latteliquidglass.so` on both manifest and manifestless paths. A user uninstall
  (`uninstall.sh --user`) does **not** remove a manually installed system-wide
  plugin copy by default; pass `uninstall.sh --remove-kwin-glass` to remove that
  system copy explicitly (unmanaged files only, after unloading the effect).

### Install script options

```bash
bash install.sh --help
bash install.sh Debug                  # debug build
bash install.sh --no-clean             # skip cleanup on shared-prefix upgrades
bash install.sh --clean-build          # rebuild from scratch instead of incrementally
bash install.sh --user --install-kwin-glass # also install glass shader plugin system-wide
bash install.sh --clean --purge-user-data
bash install.sh --user Debug           # install to ~/.local/opt/latte-dock-ng-dev
bash install.sh --jobs 2               # cap at 2 parallel compile jobs
```

With `--clean --purge-user-data`, the script removes user configuration only
after it has published the new installation.

### User Debug installation

From the source checkout, build and install the Debug version under your
user account. Run the launcher from a terminal in your Plasma Wayland
session.

```bash
bash install.sh --user Debug
~/.local/bin/latte-dock-ng-dev --replace --debug > /tmp/latte-ng.log 2>&1
```

The Debug install lives under `~/.local/opt/latte-dock-ng-dev` and can coexist
on disk with the system package. `--replace` replaces the running Latte
instance. To return to the system copy, quit the Debug instance and start
**Latte Dock NG** from the applications menu.

The source install includes Latte Spacer. Open the widget explorer from a
Latte Dock or Panel and search for **Latte Spacer**. For testing the blueprint
editor or collecting session logs, see the
[runtime retest workflow](docs/development-testing-guide.md#runtime-retest-workflow).

## Uninstall

```bash
bash uninstall.sh
```

Use the package manager to remove a package-managed system installation.
Before a system install or uninstall modifies files under `/usr`, the source
scripts check their planned changes against the native package database. If a
package owns any target file, resolve that ownership with the package manager
before retrying. This applies to files in the install manifest and to legacy
uninstall cleanup.

Uninstall script options:

```bash
bash uninstall.sh --help
bash uninstall.sh --dry-run
bash uninstall.sh --purge-user-data
bash uninstall.sh --manifest build/install_manifest.txt --dry-run
bash uninstall.sh --user --remove-kwin-glass --dry-run # preview removing system glass plugin
```

An explicit `--manifest` must point to a readable file. Leave out the option
to use the installed manifest or the legacy installation lookup.

## NixOS

### Prerequisites

Unlike the distros above, there's no dependency-install step. `default.nix`
lists every Qt6/KF6 dependency and Nix builds them all in one derivation.
Have Nix installed and skip straight to building.

For getting it installed on your system rather than building it locally,
add the flake as an input and apply its module:

```nix
# flake.nix
inputs.latte-dock-ng.url = "github:ruizhi-lab/latte-dock-ng";

# in your nixosSystem call
nixpkgs.lib.nixosSystem {
  system = "x86_64-linux";
  modules = [
    inputs.latte-dock-ng.nixosModules.default
    ./configuration.nix
  ];
};
```

The module exposes `pkgs.latte-dock-ng`; add it to system packages:

```nix
# configuration.nix
{ pkgs, ... }: {
  environment.systemPackages = [ pkgs.latte-dock-ng ];
}
```

Or build/run it without adding it as a flake input:

```bash
nix build github:ruizhi-lab/latte-dock-ng
nix run github:ruizhi-lab/latte-dock-ng
```

### Ad hoc, without cloning

```bash
nix-build -E 'with import <nixpkgs> {}; callPackage (fetchTarball "https://github.com/ruizhi-lab/latte-dock-ng/archive/refs/heads/main.tar.gz") {}'
./result/bin/latte-dock-ng
```

### From a local clone

```bash
git clone https://github.com/ruizhi-lab/latte-dock-ng.git
cd latte-dock-ng
nix-build
./result/bin/latte-dock-ng
```

## Docker Build Verification

Docker images are provided to verify the build on each supported distribution.

```bash
cd docker
docker compose run --rm arch       # Arch Linux
docker compose run --rm fedora     # Fedora 45
docker compose run --rm opensuse   # openSUSE Tumbleweed
docker compose run --rm mageia     # Mageia Cauldron (Mageia 11 development)
docker compose run --rm ubuntu     # Ubuntu 26.04
docker compose run --rm debian     # Debian 13 (current stable)
docker compose run --rm gentoo     # Gentoo
docker compose run --rm nixos      # NixOS (nixos-unstable)
```

For Debian testing, run the verifier directly:

```bash
docker build -f Dockerfile.debian-testing -t latte-debian-testing .
docker run --rm -v "$PWD/..:/src:ro" --tmpfs /build:exec -w /build \
  latte-debian-testing bash /src/docker/verify-install.sh debian-testing
```

Each command builds a container with all dependencies installed, then runs
the full verification pipeline:
1. cmake configure + compile
2. cmake --install (system install to /usr)
3. Verify key installed files exist
4. Uninstall dry-run + actual uninstall
5. Verify files are removed

A successful run ends with `=== <DISTRO>: BUILD + INSTALL + UNINSTALL SUCCESS ===`.

The GitHub Actions package job additionally builds and installs the native
`pkg.tar.zst`, RPM, or DEB with the target distribution's package manager.

`nixos` follows a different pipeline, since there's no apt/cmake step: it
builds `default.nix` with `nix-build`, then installs and uninstalls it with
`nix-env` instead of the source install scripts. The local Nix image defaults
to `nixos/nix:2.36.0`. Set `LATTE_NIX_VERSION` to verify a different tag with
Compose. The Dockerfile explicitly refreshes the `nixos-unstable` channel at
build time.
