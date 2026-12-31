---
name: latte-runtime-retest
description: Use when verifying Latte Dock NG runtime changes in a Plasma desktop session, including QML behavior, clean quit, and crash A/B checks.
---

# Latte runtime retest

Follow the [runtime workflow](../../../docs/development-testing-guide.md#runtime-retest-workflow)
and [remote VM guide](../../../docs/development-testing-guide.md#remote-vm-gui-testing)
when applicable.

- Coordinate live-session interruption. Launch the user Debug install through
  `systemd-run --user` with a fresh log and isolated layouts or configuration.
  Stop only the exact test unit/PID, then restore the original dock and settings.
- Exercise the actual UI and clean quit. Verify visible output or helper state;
  an input-command exit code or D-Bus reply alone is not proof. Use a persistent
  pointer device and pointer-included screenshots where the capture tool supports them reliably. Capture only
  the evidence needed for the changed behavior, prefer focused logs over full
  dumps, and avoid repeating equivalent screenshots or runtime queries. Inspect
  full logs when a failure requires them. Release every injected key and remove
  temporary input devices.
- For crashes, compare coredump evidence before and after the fix. For blueprint
  changes, cover Dock and Justify Panel on mixed-scale outputs, pencil
  cancellation, ruler/Spacer wheel input, insertion, task sorting, and teardown.
