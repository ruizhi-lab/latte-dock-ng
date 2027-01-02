---
name: latte-runtime-retest
description: Use when verifying Latte Dock NG runtime changes in a Plasma desktop session (QML behavior, clean quit, crash A/B checks).
---

# Latte runtime retest

Follow the [runtime retest guide](../../../docs/runtime-retest-guide.md) for install,
`systemd-run --user` Debug launch, session environment, pointer screenshots and logs.

- Coordinate session interruptions. Use isolated layout/config and a fresh log;
  stop only the exact test unit or PID (never `pkill -f latte-dock-ng`). Restore the
  original dock, settings, input devices and every injected key.
- Require real UI evidence (visible output or helper state): exit codes or D-Bus
  replies alone are not proof. Use a persistent pointer device and pointer-included
  screenshots where reliable; capture focused evidence, not redundant shots.
- Clean teardown: no new cores in `coredumpctl list` and expected quit/destructor
  markers in the log. Crash fixes: reproduce core with previous binary, then verify
  no new core with the fixed binary.
- Blueprint retest list: Dock and Justify Panel on mixed-scale outputs, pencil
  cancel, ruler/Spacer wheel, insertion, task sorting, and clean teardown.
