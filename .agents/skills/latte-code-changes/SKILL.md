---
name: latte-code-changes
description: Use when implementing or changing Latte Dock NG C++, QML, build scripts, packaging, or user help, and when verifying the change.
---

# Latte code changes

- Follow [architecture contracts](../../../docs/architecture-contracts.md) and
  nearby code. Give mutable state one owner; use typed context-bound connections
  and guard queued work and teardown. Use C++20, initialized members, const
  correctness and KDE i18n (`i18n`/`i18nc`).
- Match formatting; run `formatter.sh` on touched C++ files only when it adds no
  unrelated whole-file churn. Use explicit typed QML inputs and reactive bindings;
  verify generated modules in their host (not a standalone runner). Preserve
  host exports and plugin dependencies; review CI/packaging on dependency changes.
- Before pushing QML changes run `scripts/qmllint-local-check.sh` (`added: []`);
  never edit `docs/qmllint-baseline.json` locally — refresh from CI evidence only.
- Keep tool use economical: read relevant ranges, batch independent calls, don't
  reread after successful Edit/Write, keep progress notes short. Use mechanical
  batch edits for repetitive locale edits.
- Required gates: [testing guide](../../../docs/development-testing-guide.md#required-verification)
  (GCC and Clang builds, tests, QML checks, `-j8` where practical). Retest desktop
  changes with the [runtime skill](../latte-runtime-retest/SKILL.md). Run
  `handbookdocumenttest` after direct handbook edits.
