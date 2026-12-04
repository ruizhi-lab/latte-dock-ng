---
name: latte-runtime-retest
description: Verify Latte Dock NG runtime changes in a Plasma desktop session, including QML behavior, clean quit, and crash A/B checks.
---

# Latte runtime retest

Read the [Runtime Retest Workflow](../../../docs/development-testing-guide.md#runtime-retest-workflow).
Use [Remote VM GUI Testing](../../../docs/development-testing-guide.md#remote-vm-gui-testing)
when the target is a VM.

- Use the isolated user-mode Debug install and `~/.local/bin/latte-dock-ng-dev`.
  Launch through `systemd-run --user` bound to the graphical session. A bare
  SSH shell can trigger a KSycoca rebuild loop even with `dev-env.sh`.
- Stop the test process with `pkill -x latte-dock-ng` or stop its exact user
  unit. A substring match can kill the shell running the test.
- Start with `--debug` and capture a fresh `/tmp/latte-ng.log`. In minimal
  environments use `--log-file` and set `QT_LOGGING_RULES='latte*=true'` as
  needed to expose Latte diagnostics.
- Exercise the changed behavior and its relevant lifecycle. Prefer isolated
  layouts and profiles. If the test temporarily changes live Plasma settings,
  record the original values and verify restoration before reporting completion.
- Inspect new warnings and errors and verify the expected teardown markers.
  For crash fixes, record a coredump baseline, reproduce against the pre-fix
  binary, and repeat with the fix. Follow the guide's logout simulation when
  validating logout handling.
