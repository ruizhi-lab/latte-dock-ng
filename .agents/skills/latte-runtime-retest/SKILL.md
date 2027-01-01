---
name: latte-runtime-retest
description: Use when verifying Latte Dock NG runtime changes in a Plasma desktop session, including QML behavior, clean quit, and crash A/B checks.
---

# Latte runtime retest

Follow the [runtime workflow](../../../docs/development-testing-guide.md#runtime-retest-workflow)
and [remote VM guide](../../../docs/development-testing-guide.md#remote-vm-gui-testing).

- Coordinate session interruptions. Launch the user Debug install via
  `systemd-run --user` with a fresh log and isolated layout/config; stop only the
  exact test unit/PID (never `pkill -f latte-dock-ng`) and restore original dock,
  settings, input devices and injected keys.
- Exercise the real UI and verify visible output or helper state (exit codes or
  D-Bus replies alone are not proof). Use a persistent pointer device and
  pointer-included screenshots where reliable. Capture focused evidence; avoid
  redundant screenshots/queries unless a failure needs full logs.
- Verify clean teardown (no new cores, expected quit/destructor markers). For
  crash fixes, compare cores before and after the fix. Blueprint changes require
  Dock and Justify Panel on mixed-scale outputs, pencil cancel, ruler/Spacer wheel,
  insertion, task sorting and teardown checks.
