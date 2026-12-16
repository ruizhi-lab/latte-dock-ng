---
name: latte-code-changes
description: Apply Latte Dock NG coding conventions and verify changes to C++, QML, build scripts, packaging, and user help.
---

# Latte code changes

- Follow the [architecture contracts](../../../docs/architecture-contracts.md)
  and nearby code. Give mutable state one owner. Use typed, context-bound
  connections and guard queued work and teardown.
- Use C++20, initialized members, const-correctness, and KDE translations.
  Match nearby formatting; use `formatter.sh` on touched C++ files only when it
  does not add unrelated whole-file changes. In QML use explicit typed inputs
  and reactive bindings. Verify generated modules in their intended host.
  Before pushing QML changes, run `scripts/qmllint-local-check.sh`; refresh
  `docs/qmllint-baseline.json` only from CI evidence when file coverage or
  diagnostics change.
- Preserve generated dependencies and plugin exports. Review relevant CI and
  packaging when dependencies change.
- Use the [build, test, and QML gates](../../../docs/development-testing-guide.md#required-verification).
  Build with `-j8` where practical. Use the [runtime skill](../latte-runtime-retest/SKILL.md)
  for desktop changes. Run `handbookdocumenttest` for direct handbook edits.
- Debian stable and Arch VMs cover lower and upper Plasma baselines.
