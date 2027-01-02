# Runtime Retest Guide

Plasma desktop session retest procedures for Latte Dock NG. For default build
and test gates see [Required Verification](development-testing-guide.md#required-verification);
for specialized behavior checks inside the desktop see
[Specialized Plasma Retests](development-testing-guide.md#specialized-plasma-retests)
and [compositor simulations](compositor-simulations.md).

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
   D-Bus reply alone is not proof. Run the [logout simulation](compositor-simulations.md#logout-simulation)
   before logout-handling changes, but do not treat it as a real logout test.

4. Stop the exact transient unit and verify clean teardown:
   - `coredumpctl list` has no new `latte-dock-ng` entry relative to the baseline.
   - The log has no `Fatal`, `ASSERT`, `Segmentation`, or `KCrash` and ends with
     `Latte Corona - deleted...` and `QuickWindowSystem destructed`.
   - Signal-driven quit logs `KSignalHandler received signal 15` and
     `calling quit()`.
   - New warnings or errors are explained before further risky changes.

   The `latte-runtime-retest` skill also bundles a Python stdlib checker at
   `.agents/skills/latte-runtime-retest/scripts/retest_checks.py` for these steps:
   `coredump-baseline --out /tmp/cores.json`, `coredump-diff --baseline /tmp/cores.json`,
   `check-log /tmp/latte-ng.log`, and `stop-unit <exact-unit>.service`.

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

Use a persistent pointer device: relative input is accelerated, so establish origin (0,0) via large negative move and verify position in a pointer-included screenshot. Release every injected key explicitly (e.g. `ydotool`/`XTest` exit status alone is not proof; release key codes such as `28:1 28:0` and never clean up with `pkill -f`). Remove only test-created daemons/devices.

Installed QML probes can be masked by `~/.cache/lattedock/qmlcache`. Preserve
the cache, force a fresh compile in an isolated test, verify that the probe
loaded, and restore source and cache afterward.
