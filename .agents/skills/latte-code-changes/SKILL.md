---
name: latte-code-changes
description: Apply Latte Dock NG coding conventions and verify changes to C++, QML, build scripts, packaging, and user help.
---

# Latte code changes

- Read the relevant section of the [architecture overview](../../../docs/architecture-overview.md)
  before changing ownership, process boundaries, layout coordination, or QML
  registration. Read nearby invariants before editing. Document non-obvious
  workarounds beside the implementation, with the authoritative state and
  the failure the constraint prevents.
- Use C++20 and the [CMake dependency floors](../../../CMakeLists.txt).
  Use const-correctness, initialized members, `override`, scoped ownership,
  `QStringLiteral`, and KDE translations. Run `formatter.sh` on touched C++
  files and review the diff. Keep QObject ownership unambiguous, guard
  independently destroyed references with `QPointer`, and respect thread
  affinity and shutdown order.
- Use typed connections and context-bound callbacks. Guard captures and
  reject stale queued work. Keep UI paths nonblocking and async work bounded.
  Notify QML when a mutable C++ property changes, and reserve `CONSTANT` for
  lifetime invariants. Validate external input and define IPC limits, timeout,
  cancellation, and failure paths.
- In QML use typed properties, explicit inputs, qualified access, and reactive
  bindings. Account for binding replacement and give deferred work a teardown
  path. Keep visual state in QML and shared decisions with their owner.
  Explain necessary dynamic Plasma access. Verify generated `qmldir`, plugin,
  and named `.qmltypes` metadata and test modules in their intended host.
- For [blueprint editor changes](../../../docs/blueprint-editor-design-and-execution-plan.md),
  use the edited view's effective pencil state for containment reordering and
  Justify handles. Keep one drag path in control through release or
  cancellation. Preview changes in the containment layout manager and persist
  the order on drop. On cancellation, restore the committed order without
  writing the preview. Keep task sorting and Widget Explorer insertion
  independent. When changing the ruler, route wheel input to the same bounded
  settings operation used by its arrow controls.
- Scope build targets and flags. Declare generated dependencies and preserve
  PIC, AUTOMOC, and host symbol requirements. Review build versus runtime
  dependencies and update affected CI, Docker, Nix, and packaging definitions.
  Quote shell paths, propagate errors, and isolate test state.
- Use the [build and test presets](../../../docs/development-testing-guide.md#required-verification)
  and the [QML checks](../../../docs/development-testing-guide.md#deep-qml-lint-and-baseline-review).
  Build with `-j8` unless constrained. Both compilers must produce zero warnings
  and errors under KDECompilerSettings. Explain warning suppressions. Exercise
  production logic, boundaries, failure and teardown with bounded waits and
  isolated D-Bus sessions. Use the
  [runtime retest skill](../latte-runtime-retest/SKILL.md) for live changes.
  When removing code, verify compilation, runtime behavior, and Debug logs.
- For user-visible changes, keep English help and affected translations aligned
  with labels, defaults, scope, presets, and Advanced-mode visibility. When
  adding or dropping a language, update selectors and test English fallback.
  Run `handbookdocumenttest`. For documentation-only edits, verify accuracy,
  links, and whitespace.
- Prefer China-hosted Docker and package/Nix mirrors for local runs, via Compose
  args or environment overrides. Preserve upstream Dockerfile defaults and
  GitHub workflow settings. The `debian-stable` and `archlinux` VMs are
  available for dependency upgrades and compatibility checks.
