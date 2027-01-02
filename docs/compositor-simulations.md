# Compositor Simulation Retests

Specialized compositor and input retests that run Latte Dock NG inside nested,
headless KWin Wayland sessions on private D-Bus buses. They are not part of the
default build and test gates; run them when touching the matching behavior
(logout handling, compositor window positioning, or input routing/masks). For
full desktop-session retests see the [runtime retest guide](runtime-retest-guide.md).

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

## Lock and compositor window position simulation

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

## Input routing and input-mask simulation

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

Isolation and privilege requirements:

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
