# Development Testing Guide

Add focused regression coverage for behavior changes, especially layout data,
indicator packages, QML plugins, window metadata, settings, and import/export.
For profiling and A/B comparisons, use the
[performance validation guide](performance-validation-guide.md).

## Test Targets

Autotests live under `autotests/` and require `BUILD_TESTING=ON`. They cover
production data and settings models, QML plugins and source contracts, window
and compositor helpers, packaging, install paths, and logout-simulation guards.
Test executables are `EXCLUDE_FROM_ALL`; build the `latte-autotests` aggregate
target explicitly.

## Required Verification

Code and build changes need clean GCC and Clang builds, their test suites, and
QML checks. Report any skipped gate. Use separate build directories so compiler
configuration and generated files cannot contaminate each other.

The schema-v2 presets build the application and `latte-autotests` with eight
jobs:

```bash
cmake --list-presets
cmake --preset gcc-debug
cmake --build --preset gcc-debug
ctest --preset gcc-debug

cmake --preset clang-debug
cmake --build --preset clang-debug
ctest --preset clang-debug
```

Use `gcc-release` or `clang-release` for Release verification. The presets
require CMake 3.20 or newer. Dependency floors are defined in the root
`CMakeLists.txt`; distro images verify their own dependency versions. Adjust
parallelism to the host without starving the desktop.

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

Install and uninstall behavior is covered by `installscriptbehaviortest` in the
CTest suite. When KWin development headers are found, builds also produce the
optional `latteliquidglass` KWin effect. KWin only loads C++ effects from its
system plugin directory, so user-prefix installs keep the plugin inside the
prefix and print the exact `sudo install -Dm755` command for copying it there
plus a reminder to restart the Plasma session afterwards (liquid/frosted shaders
fall back to native blur until KWin can load it). Passing `--install-kwin-glass`
to a user install instead installs that plugin into the system KWin plugin
directory atomically after unloading the effect and refusing package-owned
targets, and warns when an existing system copy differs from the new build on
default installs. User and system uninstalls unload a running `latteliquidglass`
effect best-effort (dry runs never touch a running KWin); system uninstalls check
package ownership and remove `latteliquidglass.so` on both manifest and
manifestless cleanup paths. `uninstall.sh --remove-kwin-glass` explicitly removes
an unmanaged system-wide plugin copy. KWin caches
loaded effect binaries in memory, so restart the Plasma session after updating a
system-installed KWin effect binary. Run ShellCheck over their entry points and
verification helpers:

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

The syntax check and build-aware deep check use the Git-tracked inventory from
`scripts/qmllint-files.sh`. Deep lint records raw JSON, stderr, file coverage,
and process exit codes. It also checks generated Latte `qmldir` files against
their plugin libraries and typeinfo files.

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

Baseline comparison requires the reviewed Ubuntu 26.04/KDE Neon `release
resolute` toolchain fingerprint. GitHub Build jobs prefer KDE Neon and fall back
to Ubuntu 26.04 native packages when both Neon mirrors are unreachable; in that
fallback mode CI runs `qmllint-deep.sh` with `--no-baseline` (lint, coverage,
module and import checks still run, without cross-toolchain count comparison).
A local run with another fingerprint can check syntax, imports, and coverage,
but cannot validate the CI baseline. Never copy
a current report over the baseline to clear a failure. For a toolchain revision
change, collect a complete CI-toolchain report and review all diagnostic
additions and removals before updating the baseline. When QML files are added,
removed, or renamed, run `check-coverage` (or `ctest`, which includes
`qmllintbaselinecoveragetest`) before pushing and refresh the baseline inventory
from a CI toolchain report.

Resolve diagnostics against the runtime owner of Plasma context properties,
delegate roles, and `QObject`/`QQuickItem` references. Avoid fake declarations
and whole-file suppressions. Syntax errors, failed processes, incomplete
coverage, and broken build-owned imports fail independently of the baseline.
Standalone lint cannot validate `org.kde.latte.private.app`, which resolves
symbols from the application host; use its build and application smoke tests.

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

Use a user-mode Debug build for shell integration, Wayland focus, popup, window
lifecycle, and shutdown behavior. Coordinate with the user before interrupting
a live desktop, use isolated layouts or a temporary configuration root, and
restore the original dock and settings afterward.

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

   The transient unit inherits the Plasma session environment and has an
   independent cgroup. `PartOf=` ties it to logout; `--collect` removes it after
   it stops. Verify `/proc/<pid>/exe` and the launch log before testing.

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

An SSH shell does not inherit the active Plasma session. Inspect the user
manager environment and start the dock through `systemd-run --user` as above:

```bash
systemctl --user show-environment
```

The Debug launcher applies `~/.config/latte-dock-ng/dev-env.sh`; its executable,
QML modules, and packages live under `~/.local/opt/latte-dock-ng-dev`. A Release
user install uses `~/.local/bin/latte-dock-ng`. Do not construct QML import or
data roots manually, and do not use a separate `/tmp` prefix for compositor
integration tests: KWin can match privileged interfaces against the registered
desktop executable.

GUI tools launched over SSH also need the session environment. Import at least
`DISPLAY`, `WAYLAND_DISPLAY`, `XDG_SESSION_TYPE`, `XDG_RUNTIME_DIR`,
`DBUS_SESSION_BUS_ADDRESS`, `XAUTHORITY`, `XDG_CONFIG_DIRS`, `XDG_DATA_DIRS`,
and the KDE/language variables before starting them. Do not print or copy
Xauthority contents. If `dev-env.sh` is sourced, import the Plasma variables
first so the debug environment extends the correct session values.

For visual verification, capture the pointer as well as the dock:

```bash
spectacle --background --nonotify --pointer --output /tmp/latte-vm-hover.png
```

Use a persistent, authorized pointer device for hover tests. Relative input is
accelerated, so establish a known origin, identify the target in a screenshot,
and recapture after each move. Do not infer success from `ydotool`, XTest, or an
XWayland pointer query. Explicitly release every injected key, for example
`ydotool key 28:1 28:0`, and assert one state change before continuing. Stop
only the temporary input daemon or device created for the test.

Keep `XDG_CONFIG_DIRS` aligned with the Plasma session; mismatches can rewrite
KSycoca repeatedly and invalidate idle measurements. Restart a dock launched
without Wayland variables before diagnosing preview failures, because its
fail-closed preview state persists for that process.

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

## Coverage Estimate

The coarse coverage estimate counts production `.cpp` files referenced by test
or runtime smoke targets; it is not line or branch coverage.

```bash
python3 autotests/coverageestimate.py
```

Report the estimate after each test commit.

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
