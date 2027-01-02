# Development Testing Guide

Add focused regression coverage for behavior changes, especially layout data,
indicator packages, QML plugins, window metadata, settings, and import/export.
For profiling and A/B comparisons, use the
[performance validation guide](performance-validation-guide.md).

## Test Targets

Autotests live in `autotests/` (`BUILD_TESTING=ON`) and cover production models,
QML plugins, contracts, helpers, packaging and guards.
Executables are `EXCLUDE_FROM_ALL`; build `latte-autotests` explicitly.

## Required Verification

Code/build changes need clean GCC and Clang builds, tests and QML checks. Report
skipped gates and use separate build dirs per compiler. Presets build with 8 jobs:

```bash
cmake --list-presets
cmake --preset gcc-debug
cmake --build --preset gcc-debug
ctest --preset gcc-debug

cmake --preset clang-debug
cmake --build --preset clang-debug
ctest --preset clang-debug
```

Use `gcc-release` or `clang-release` for Release builds (CMake 3.20+; floors in
`CMakeLists.txt`). Adjust jobs to avoid starving the desktop.

The equivalent explicit test-only builds are:

```bash
cmake -S . -B build-autotests-gcc -DBUILD_TESTING=ON
cmake --build build-autotests-gcc --target latte-autotests --parallel 8
ctest --test-dir build-autotests-gcc --output-on-failure

CC=clang CXX=clang++ cmake -S . -B build-autotests-clang -DBUILD_TESTING=ON
cmake --build build-autotests-clang --target latte-autotests --parallel 8
ctest --test-dir build-autotests-clang --output-on-failure
```

After tests pass, verify the regular user install path:

```bash
./install.sh --user --jobs 8
```

### Shell script checks

`installscriptbehaviortest` covers install/uninstall behavior. Glass plugin install/uninstall semantics are in [KWin glass effect plugin](../INSTALLATION.md#kwin-glass-effect-plugin). KWin caches loaded effect binaries, so restart the Plasma session after a system plugin update. Run ShellCheck:

```bash
shellcheck --shell=bash --severity=warning \
  install.sh uninstall.sh \
  scripts/install-common.sh scripts/check-system-package.sh \
  docker/verify-install.sh
```

### clang-tidy and clazy gates

The clang-tidy and clazy runners use explicit `GATED_CHECKS`, never check-level
wildcards. Each check has a fixture that must be rejected under production
flags. Production sources are analyzed with their target flags; test and
generated sources are excluded. A clean result is meaningful only when the
fixture and enabled-check validation also passes.

Run both gates from a built Clang Debug tree. clazy additionally requires
`clazy-standalone` in `PATH`:

```bash
python3 scripts/test-clang-tidy.py --build-dir build/modernization/clang-debug
python3 scripts/test-clazy.py --build-dir build/modernization/clang-debug
```

To inventory non-gated clazy findings without failing the run:

```bash
python3 scripts/test-clazy.py --build-dir build/modernization/clang-debug \
    --inventory level0,level1 --report /tmp/clazy-inventory.json
```

To gate another clazy check, first fix all its findings, confirm an empty
inventory, add the smallest compiling fixture under `autotests/clazy/`, and add
its name to `GATED_CHECKS` alphabetically. Use the Clang Debug job in
`.github/workflows/build.yml` for the CI tool setup.

### Deep QML lint and baseline review

Lint uses Git-tracked files from `scripts/qmllint-files.sh`. Deep lint records JSON/stderr, verifies file coverage and exit codes, and checks generated `qmldir` files against plugin libraries and typeinfo:

```bash
bash scripts/qmllint.sh
python3 scripts/qmllint-baseline.py check-coverage \
    --baseline docs/qmllint-baseline.json --source-root .
bash scripts/qmllint-deep.sh build/modernization/gcc-debug
python3 scripts/qmllint-baseline.py compare \
    --baseline docs/qmllint-baseline.json \
    --current build/modernization/gcc-debug/qmllint-baseline/current.json
```

For QML development, record a local reference on a clean tree and run the local
gate before pushing. The local reference catches diagnostics added by the
change with the local toolchain, independently of the CI baseline fingerprint:

```bash
bash scripts/qmllint-local-check.sh build/modernization/gcc-debug --record
bash scripts/qmllint-local-check.sh build/modernization/gcc-debug
```

Baseline comparison needs the reviewed Ubuntu 26.04/KDE Neon `release resolute` toolchain. CI prefers KDE Neon and falls back to Ubuntu 26.04 native packages (`--no-baseline` still checks lint, coverage, modules and imports). Never copy a local run over `docs/qmllint-baseline.json`: update baseline and file coverage (`check-coverage` / `qmllintbaselinecoveragetest`) only from reviewed CI reports. Resolve warnings via real runtime owners, not fake types or broad suppressions. Syntax errors, failed processes, incomplete coverage and broken imports fail regardless of baseline; `org.kde.latte.private.app` resolves host symbols only in app builds and smoke tests.

## Adding Tests

- Prefer narrow tests that exercise production code directly. Isolate config,
  package, archive, and install paths with temporary directories, test stubs,
  or environment-controlled roots.
- Never copy test artifacts into `/usr`, overwrite system Plasma files, or
  depend on the developer's live desktop configuration.
- Prefer `QQmlComponent` smoke tests that load built plugins or packages. Keep
  source-level contracts only for behavior that requires a live Plasma shell,
  KWin, or a third-party applet.
- If a test exposes a production bug, keep the regression and make the smallest
  fix that satisfies the documented behavior.
- CMake helper modules keep target resolution, compiler warning relaxation, and packaging metadata out of the top-level build file.
- Limit QML import modernization and warning cleanup to the touched area.
  Remove one relaxed compiler flag at a time and rerun GCC/Clang tests.
- Treat private Plasma imports and `Latte::Corona` shutdown ordering as focused
  maintenance risks requiring tests and runtime reproduction.
- `app/knscompat.cpp` creates user-local QML overrides for KNS. Use
  `LATTE_DISABLE_KNS_COMPAT=1` for diagnosis and its system/user root overrides
  for isolated tests instead of modifying the real user QML tree.

## Runtime Retest Workflow

Use a user Debug build for Wayland/shell integration. Coordinate interruptions,
isolate layout/config and restore the original dock afterwards.

1. Install the modified code. Repeat a user-local install after a Plasma update
   that changes the `libplasma` soname.

   ```bash
   ./install.sh --user Debug --jobs 8
   ldd ~/.local/opt/latte-dock-ng-dev/bin/latte-dock-ng | grep "not found"
   ```

2. Record a coredump baseline, stop the running dock by an exact unit or process
   name, and launch through the user manager with a fresh log. Never use
   `pkill -f` with a command line containing `latte-dock-ng`.

   ```bash
   pkill -x latte-dock-ng || true
   rm -f /tmp/latte-ng.log
   cat > /tmp/launch-latte.sh << 'SCRIPT'
   #!/bin/bash
   exec ~/.local/bin/latte-dock-ng-dev --replace --debug > /tmp/latte-ng.log 2>&1
   SCRIPT
   chmod +x /tmp/launch-latte.sh
   systemd-run --user --collect --unit="latte-dock-ng-debug-$(date +%Y%m%d-%H%M%S)" \
     -p PartOf=graphical-session.target -p After=graphical-session.target \
     -p TimeoutStopSec=5s /tmp/launch-latte.sh
   sleep 5
   pgrep -x latte-dock-ng
   ```

   Inherits Plasma's session environment; `PartOf=` ties it to logout and
   `--collect` cleans up after stop. Verify `/proc/<pid>/exe` and log first.

3. Exercise the actual UI and the exact changed scenario. Verify visible output,
   helper lifecycle, or another direct effect; an input-command exit code or a
   D-Bus reply alone is not proof. Run the [logout simulation](#logout-simulation)
   before logout-handling changes, but do not treat it as a real logout test.

4. Stop the exact transient unit and verify clean teardown:
   - `coredumpctl list` has no new `latte-dock-ng` entry relative to the baseline.
   - The log has no `Fatal`, `ASSERT`, `Segmentation`, or `KCrash` and ends with
     `Latte Corona - deleted...` and `QuickWindowSystem destructed`.
   - Signal-driven quit logs `KSignalHandler received signal 15` and
     `calling quit()`.
   - New warnings or errors are explained before further risky changes.

5. Restore the original dock and remove temporary configuration, input devices,
   screenshots, and logs when they are no longer needed.

For crash fixes, reproduce with the previous binary and confirm a fresh core,
then repeat with the fixed binary and confirm that no new core appears.

## Remote VM GUI Testing

An SSH shell does not inherit Plasma's environment; import it and launch via `systemd-run --user`:

```bash
systemctl --user show-environment
```

The Debug launcher applies `~/.config/latte-dock-ng/dev-env.sh`; its executable,
QML modules, and packages live under `~/.local/opt/latte-dock-ng-dev`. A Release
user install uses `~/.local/bin/latte-dock-ng`. Do not construct QML import or
data roots manually, and do not use a separate `/tmp` prefix for compositor
integration tests: KWin can match privileged interfaces against the registered
desktop executable.

SSH-launched GUI tools need session env (`DISPLAY`, `WAYLAND_DISPLAY`, `XDG_SESSION_TYPE`, `XDG_RUNTIME_DIR`, `DBUS_SESSION_BUS_ADDRESS`, `XAUTHORITY`, `XDG_CONFIG_DIRS`, `XDG_DATA_DIRS`, KDE/locale vars; never print Xauthority; load Plasma vars before `dev-env.sh`). Keep `XDG_CONFIG_DIRS` aligned with Plasma to avoid KSycoca rewrite loops. Preview failures from a dock launched without Wayland vars persist for that process — restart it with Wayland env.

For visual verification, capture the pointer as well as the dock:

```bash
spectacle --background --nonotify --pointer --output /tmp/latte-vm-hover.png
```

Use a persistent pointer device: relative input is accelerated, so establish origin (0,0) via large negative move, verify position in a pointer-included screenshot and release every injected key (e.g. `ydotool`/`XTest` success alone is not proof; avoid `pkill -f` explicitly release keys like `28:1 28:0`). Remove only test-created daemons/devices.

Installed QML probes can be masked by `~/.cache/lattedock/qmlcache`. Preserve
the cache, force a fresh compile in an isolated test, verify that the probe
loaded, and restore source and cache afterward.

## Specialized Plasma Retests

### Isolated window previews

Confirm that the default hover action keeps previews disabled. Enable **Preview
Windows** and test single, grouped, and minimized tasks, rapid hover changes,
all four edges, screen changes, auto-hide, and parabolic zoom. Close a previewed
window and quit with a preview visible. Helper termination or capture failure
must restore title tooltips and leave the dock responsive. Run
`previewprocessunittest` and `sourcecontracttest` in addition to compositor
placement checks.

### Present Windows on Wayland

Open two windows of one application and select **Present Windows** for its Latte
task action. Clicking the group must show KWin's window selector rather than
cycle focus; also verify `org.kde.kwin.Effects.activeEffects` on `/Effects`.
Cover minimized group members, single-window activation, and temporary
`windowview` unloading. Restore the effect immediately and verify that the next
click presents again without restarting Latte.

## Logout Simulation

`scripts/test-logout-simulation.py` exercises `Session::ShutdownMonitor` in a
nested, headless KWin with fake ksmserver and plasma-shutdown services:

- `confirm-cancel-complete`: confirmation hides dock windows, cancellation
  restores them, and a later confirmed logout exits cleanly.
- `blocker`: a refusing window remains visible while the dock stays responsive;
  cancellation restores the dock.
- `sigterm`: SIGTERM exits with status 0 and the expected teardown markers.

```bash
python3 scripts/test-logout-simulation.py --install
python3 scripts/test-logout-simulation.py --latte /usr/bin/latte-dock-ng --home "$HOME/latte-sim-packaged"
```

Results and logs are written below `~/.cache/latte-logout-simulation/runs/`.
Exit status 0 means success, 1 a failed check, and 2 a setup failure.

Each scenario uses a private bus, HOME, XDG tree, `TMPDIR`, and
`XDG_RUNTIME_DIR`. It never uses `--replace` on the desktop bus, and it cleans
up processes marked as belonging to the simulation. Requirements include
`kwin_wayland`, `dbus-run-session`, Python `dbus` and `gi`, and the Qt 6 `qml`
runtime for `blocker`. `logoutsimulationtest` covers the script's parsers and
safety guards.

## Lock / compositor window position simulation (#68)

`scripts/test-lock-position-simulation.py` exercises `Positioner`'s compositor
position reassertion in a nested `kwin_wayland --virtual --no-lockscreen`. It
uses KWin scripting to move a dock's window internally (the compositor-side
displacement that `QWindow::position()` cannot see, as after lock screen or
display power cycles) and verifies that the dock pulls itself back to its target
position within +/-1 px and stays there without drift. It also checks
`#view#1` vs `#view#12` title-prefix isolation between two docks, sibling
windows staying put, and clean exit on SIGTERM. It tests KWin-internal window
displacement, not a full logind/VT lock screen session.

```bash
python3 scripts/test-lock-position-simulation.py --install
python3 scripts/test-lock-position-simulation.py --latte /usr/bin/latte-dock-ng
python3 scripts/test-lock-position-simulation.py --latte ~/.local/bin/latte-dock-ng
python3 scripts/test-lock-position-simulation.py --latte ~/.local/bin/latte-dock-ng --negative-control
```

Each scenario runs on a private bus from `dbus-run-session` with a config that
has no service directories, a fresh simulation HOME and XDG tree, and a short
private `XDG_RUNTIME_DIR` and `TMPDIR`. It never passes `--replace` and stops
leftover processes by an exact per-run environment marker. It seeds
`org.kde.latte-dock.desktop` with `Exec=<latte>` and `X-KDE-Wayland-Interfaces`
so KWin grants `org_kde_plasma_window_management`; if KWin denies that interface
the scenario exits 2 (setup error) rather than reporting a vacuous pass.

`--negative-control` runs `edge-nudge` with that privilege omitted and succeeds
only when the displaced window fails to pull back, proving the harness detects
broken compositor tracking. Exit status is 0 on pass, 1 on failed check, 2 on
setup error; logs and `result.json` are written below
`~/.cache/latte-lock-position-simulation/runs/`. `lockpositionsimulationtest`
covers the script's parsers and safety guards in ctest.

## Input routing and input-mask simulation (#81 / input masks)

`scripts/test-input-routing-simulation.py` drives pointer input through KWin's
`org_kde_kwin_fake_input` protocol inside an isolated nested
`kwin_wayland --virtual --no-lockscreen`. Unlike `QTest::mouse*`, events pass
through KWin's pointer redirection, surface input regions and Wayland
`wl_pointer` delivery. It needs three `EXCLUDE_FROM_ALL` helper targets built
from this checkout (`latteinputfakepointer` also requires `wayland-scanner` and
`fake-input.xml` from `plasma-wayland-protocols`):

```bash
cmake --build build/modernization/gcc-release --parallel 8 \
  --target latteinputfakepointer latteinputprobe latteinsposprobe
python3 scripts/test-input-routing-simulation.py --latte /usr/bin/latte-dock-ng
python3 scripts/test-input-routing-simulation.py --latte ~/.local/bin/latte-dock-ng
```

Pass `--fake-helper`, `--probe-helper` and `--pos-probe` explicitly if helpers
were built in a non-standard directory; by default the script picks the newest
matching binaries under `build/modernization/*/bin/`. Pass `--install` to build
and install this checkout into an isolated prefix home first (Debug wrapper
scripts resolve to their inner binary). `--scenario` selects one of
`input-matrix`, `input-mask-always-visible` or `input-mask-floating-gap`.

Isolation and privilege notes (learned while building the harness):

- Every scenario runs on a private `dbus-run-session` bus with no service
  directories, fresh HOME/XDG tree, short private `XDG_RUNTIME_DIR`/`TMPDIR` and
  exact run-marker cleanup. Dock is never started with `--replace`.
- KWin advertises and grants `org_kde_kwin_fake_input` only when a `.desktop`
  file with `Exec=<fake helper binary>` and
  `X-KDE-Wayland-Interfaces=org_kde_kwin_fake_input` is first in XDG data dirs.
  The script seeds that file and a matching dock desktop file automatically; if
  the fake pointer exits with no `fake_input` global or never sends `READY`,
  the scenario exits 2 (setup error) rather than passing vacuously.
- For clicks landing on a probe window, use KWin `clientGeometry` (not
  `frameGeometry`, which includes frame/shadow margins on normal windows) for
  the surface position, and compare widget-local mouse positions (Wayland Qt
  mouse events report local coordinates as global) or total press counts.
- `input-mask-*` scenarios verify `hasFloatingGapInputEventsDisabled` via the
  containment root property (`fgp=0/1`) before asserting click-through of the
  upper thickness band (and bottom screen-edge margin for floating gap) while
  icon centers remain captured. `LD_PRELOAD` position probe objects are
  heap-allocated with no QObject parent and never destroyed to avoid static or
  parent-driven double destruction at `QApplication` teardown.

Exit status is 0 on pass, 1 on failed behavioral check, 2 on setup error. Logs
and `result.json` are under `~/.cache/latte-input-routing-simulation/runs/`.
`inputroutingsimulationtest` covers the script's parsers, popup classifiers,
point selection and safety guards in ctest.

## Coverage Estimate

Estimates the fraction of production `.cpp` files referenced by tests (not line/branch coverage).

```bash
python3 autotests/coverageestimate.py
```

## Sanitizer Checks

The opt-in `gcc-asan-ubsan` preset instruments first-party C++ targets, plugins,
and helper binaries without changing the normal build and install presets:

```bash
cmake --preset gcc-asan-ubsan
cmake --build --preset gcc-asan-ubsan
ctest --preset gcc-asan-ubsan
python3 scripts/test-sanitizers.py --compiler g++
```

The fixture runner deliberately triggers address and undefined-behavior
findings. Do not install or launch the instrumented dock. Record third-party
findings with their exact target and stack before considering a narrow
suppression.

## Nix Development and Tests

`nix develop` supplies the release build dependencies and verification tools.
The flake check builds and runs autotests with software Qt rendering and a
private session bus; the package build validates the release output separately.

```bash
nix flake check --print-build-logs
nix build .#default --no-link --print-build-logs
nix develop
cmake --preset gcc-debug
cmake --build --preset gcc-debug
```
