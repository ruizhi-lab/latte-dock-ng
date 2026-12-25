---
name: latte-code-changes
description: Use when implementing or changing Latte Dock NG C++, QML, build scripts, packaging, or user help, and when verifying the change.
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
- Keep tool work economical. Read only relevant symbols and ranges, prefer
  targeted searches over whole-file reads, and do not reread files after a
  successful Edit/Write. Batch independent reads and checks, and use mechanical
  batch edits for repetitive locale/catalog updates. Avoid repeated status
  queries, full logs, screenshots and verification already valid for unchanged
  areas; the required final gates still run once. Keep progress notes short.
- Use the [build, test, and QML gates](../../../docs/development-testing-guide.md#required-verification).
  Build with `-j8` where practical. Use the [runtime skill](../latte-runtime-retest/SKILL.md)
  for desktop changes. Run `handbookdocumenttest` for direct handbook edits.
