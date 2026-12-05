---
name: latte-runtime-retest
description: Verify Latte Dock NG runtime changes in a Plasma desktop session, including QML behavior, clean quit, and crash A/B checks.
---

# Latte runtime retest

Follow the [runtime workflow](../../../docs/development-testing-guide.md#runtime-retest-workflow)
and [remote VM guide](../../../docs/development-testing-guide.md#remote-vm-gui-testing)
when applicable.

- Launch the user Debug install through `systemd-run --user` in the Plasma
  session. Use a fresh Debug log, isolated layouts, and an exact PID or unit
  for cleanup. Restore changed desktop settings.
- Exercise the actual UI, relevant lifecycle, and clean quit. For crashes,
  compare coredump evidence before and after the fix. Use a persistent pointer
  device when testing hover and leave.
- For blueprint changes, exercise Dock and Justify Panel on mixed-scale
  outputs. Check pencil cancellation, ruler and Spacer wheel targets, widget
  insertion, task sorting, and hover beside a Spacer.
