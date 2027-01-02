# Development Testing Guide

Add focused regression coverage for behavior changes, especially layout data,
indicator packages, QML plugins, window metadata, settings, and import/export.
For Plasma desktop session retests see the
[runtime retest guide](runtime-retest-guide.md); for profiling and A/B
comparisons use the [performance validation guide](performance-validation-guide.md).

## Test Targets

Autotests live in `autotests/` (`BUILD_TESTING=ON`) and cover production models,
QML plugins, contracts, helpers, packaging and guards.
Executables are `EXCLUDE_FROM_ALL`; build `latte-autotests` explicitly (the
build presets already build it alongside `all`).

## Required Verification

Run checks relevant to the change and report skips, using separate build dirs
per compiler. Presets build `all` and `latte-autotests` with 8 jobs, and test
presets set `noTestsAction: error` so zero matched tests fail:

- Code/build changes: GCC and Clang debug builds and tests (presets below). QML
  changes also need the QML lint checks below.
- Shell/packaging script changes: script tests and ShellCheck (below).
- Desktop runtime changes: a Plasma retest per the
  [runtime retest guide](runtime-retest-guide.md).
- Docs-only changes: accuracy, link and whitespace checks.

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

Explicit non-preset builds compile default host targets plus `latte-autotests`:

```bash
cmake -S . -B build-autotests-gcc -DBUILD_TESTING=ON
cmake --build build-autotests-gcc --target all latte-autotests --parallel 8
ctest --test-dir build-autotests-gcc --output-on-failure --no-tests=error

CC=clang CXX=clang++ cmake -S . -B build-autotests-clang -DBUILD_TESTING=ON
cmake --build build-autotests-clang --target all latte-autotests --parallel 8
ctest --test-dir build-autotests-clang --output-on-failure --no-tests=error
```

After tests pass for build or install changes, verify the regular user install
path. `install.sh` caps parallelism from memory/cgroup limits automatically;
pass `--jobs N` only to override that cap on small hosts.

```bash
./install.sh --user
```

### QML lint

For QML changes, record a local reference on a clean QML tree before editing,
then require no added diagnostics after changes (`"added": []` in the local
comparison; the script exits non-zero on added diagnostics):

```bash
bash scripts/qmllint-local-check.sh build/modernization/gcc-debug --record
bash scripts/qmllint-local-check.sh build/modernization/gcc-debug
```

The local reference is stored in `<build-dir>/qmllint-local-reference.json` and
must be re-recorded when switching build dir or toolchain. It is independent of
`docs/qmllint-baseline.json`, which is CI-only and never edited locally.

### Shell script checks

Shell and packaging script changes run `installscriptbehaviortest` (or
`python3 autotests/installscriptbehavior.py` directly) and ShellCheck. Glass
plugin install/uninstall semantics are in [KWin glass effect plugin](../INSTALLATION.md#kwin-glass-effect-plugin).
KWin caches loaded effect binaries, so restart the Plasma session after a
system plugin update.

```bash
shellcheck --shell=bash --severity=warning \
  install.sh uninstall.sh \
  scripts/install-common.sh scripts/check-system-package.sh \
  scripts/publish-shared-install.sh \
  docker/verify-install.sh
```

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

## Static analysis and baseline maintenance

Run these gates only when touching static analysis configuration, gated
warnings, QML lint baselines, or reviewing deep QML diagnostics beyond the
local QML check. Routine verification is in
[Required Verification](#required-verification).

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

Baseline comparison needs the reviewed Ubuntu 26.04/KDE Neon `release resolute` toolchain. CI prefers KDE Neon and falls back to Ubuntu 26.04 native packages (`--no-baseline` still checks lint, coverage, modules and imports). Never copy a local run over `docs/qmllint-baseline.json`: update baseline and file coverage (`check-coverage` / `qmllintbaselinecoveragetest`) only from reviewed CI reports. Resolve warnings via real runtime owners, not fake types or broad suppressions. Syntax errors, failed processes, incomplete coverage and broken imports fail regardless of baseline; `org.kde.latte.private.app` resolves host symbols only in app builds and smoke tests.

## Specialized Plasma Retests

Nested-KWin simulations are specialized harnesses, not part of default gates;
run them when touching the corresponding behavior (details and setup in the
[compositor simulations](compositor-simulations.md) guide):

| Area | Script | Purpose / guard test |
| --- | --- | --- |
| [Logout simulation](compositor-simulations.md#logout-simulation) | `scripts/test-logout-simulation.py` | Logout confirm/cancel/blocker/SIGTERM behavior in nested KWin; `logoutsimulationtest` |
| [Window position simulation](compositor-simulations.md#lock-and-compositor-window-position-simulation) | `scripts/test-lock-position-simulation.py` | Positioner reassertion after compositor-internal window moves; `lockpositionsimulationtest` |
| [Input routing simulation](compositor-simulations.md#input-routing-and-input-mask-simulation) | `scripts/test-input-routing-simulation.py` | Wayland pointer routing and input-mask click-through; `inputroutingsimulationtest` |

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
