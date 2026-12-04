# Latte Dock NG

Universal repository instructions. Keep component invariants beside their code and
procedures in the linked guides. Use this file across agents and avoid parallel
tool-specific instruction files.

## Repository rules

- **Git** — On `main`, commit and push require explicit authorization for each
  operation. A request for both authorizes both after verification. A request
  for commit alone authorizes only commit. On other branches, explicitly
  requested implementations may be committed and pushed after verification.
  Preserve published history, work on the intended branch, and announce branch
  switches. Release tags and other remote mutations require separate authorization.
- **Writing** — Use English for source, comments, base documentation, commit
  messages, release notes, and GitHub descriptions. Keep localized guides in
  their own languages. Commit messages must omit `Co-Authored-By`,
  `Signed-off-by`, and similar attribution trailers.
- **Scope** — Keep changes focused. Reuse existing logic and avoid unrelated
  refactoring and unnecessary abstractions. Before removing code, trace all
  consumers. Verify compilation, runtime behavior, and Debug logs after removal.
- **Verification** — After each change run the relevant checks. Code/build
  changes require affected GCC and Clang builds, tests, and QML checks. Both
  compilers must produce zero warnings and errors under KDECompilerSettings.
  Explain any warning suppression. Build with `-j8` unless resource limits
  require otherwise. For documentation-only changes, check accuracy, links,
  and whitespace. Report skipped checks. After two consecutive failed fixes
  for the same issue, stop editing and provide a root-cause analysis.
- **User-visible changes** — Update [help](docs/help/README.md) in the same
  change. Keep English and affected translations aligned on labels, defaults,
  presets, scope, Advanced-mode visibility, and behavior. Run
  `handbookdocumenttest`. When changing supported languages, update the language
  selectors and check English fallback. Review changes again before release
  and record skipped languages or checks in the release notes.
- **Local infrastructure** — Prefer China-hosted Docker and package/Nix mirrors
  for local runs. Set them via local Compose args or environment overrides and
  preserve upstream Dockerfile defaults and GitHub workflow settings. Retry
  GitHub network failures through the configured local HTTP proxy. Use the
  `debian-stable` and `archlinux` VMs for dependency upgrades and compatibility work.

## On-demand references

| Task | Read |
| --- | --- |
| Architecture, lifecycle, process boundaries, and QML registration | [Architecture overview](docs/architecture-overview.md) |
| Builds, tests, QML lint, and verification | [Required verification](docs/development-testing-guide.md#required-verification) and [QML lint](docs/development-testing-guide.md#deep-qml-lint-and-baseline-review) |
| Desktop retest, clean quit, or crash verification | [Runtime retest skill](.agents/skills/latte-runtime-retest/SKILL.md) and [canonical workflow](docs/development-testing-guide.md#runtime-retest-workflow) |
| Release, only when explicitly requested | [Release workflow](docs/release-workflow.md). Build and test both `gcc-release` and `clang-release` presets before release. |
| Deferred architecture and performance work | [Modernization queue](docs/modernization-execution-queue.md) |
| Dock/Panel presets, effective type, templates, and Justify groups | [Panel implementation audit](docs/panel-mode-design-and-execution-plan.md#implementation-audit) |

## Design contracts

- **View presets** — Dock/Panel and Modern/Classic are independent choices in
  one editor, using one saved configuration per view. Explicit switches apply
  preset values to shared settings. Dock/Panel switches preserve screen, edge,
  widgets, and order, and recompute the effective type from the saved settings.
  Reloading a view applies no type preset. Panel-specific runtime behavior
  follows the effective type. Modern/Classic share all controls. Use the saved
  style as a fallback for older layouts with unset options and verify equivalent
  settings produce equivalent behavior across styles.
- **Ownership** — `Corona` coordinates services, `View` composes per-view
  behavior, and QML owns presentation. Layout coordination in `app/layouts/`
  and applet arrangement in `containment/plugin/layoutmanager.cpp` are distinct.
  Use one authoritative state source and define cache invalidation, ownership,
  cancellation, and teardown at component boundaries.
- **Compatibility** — Trace consumers of QML types and URIs, D-Bus APIs,
  persisted configuration, and installation paths. Prefer capability probes.
  Document the reason and removal condition for version-specific exceptions.
  Keep preview process isolation and fallback. Use the `latte-dock-ng` icon
  name to avoid old themes substituting legacy artwork.
- **Plasma constraints** — For Wayland popup positioning use
  `PlasmaQuick::Dialog::adjustGeometry()` as in
  [the dialog adapter](declarativeimports/core/dialog.cpp). Raw
  `QWindow::setPosition()` can report a coordinate the compositor ignored.
  Debian Plasma 6.3 lacks the filesystem `org.kde.plasma.plasmoid` module.
  Register it lazily so the Qt 6.8 attached-type lookup works.

## Coding and validation

- **C++/Qt** — Use C++20 and [CMake dependency floors](CMakeLists.txt). Follow
  nearby code and run `formatter.sh` on touched C++ files. Review its diff.
  Prefer const-correctness, initialized members, `override`, scoped ownership,
  `QStringLiteral`, and KDE translations for UI text. Keep QObject ownership
  unambiguous. Guard independently destroyed references with `QPointer`.
  Respect thread affinity and shutdown order.
- **Signals and state** — Use typed connections and context-bound callbacks.
  Guard captures and reject stale queued work. Keep interactive paths
  nonblocking and async work bounded. Give mutable C++ properties used by QML
  change notification. Use `CONSTANT` only for lifetime invariants. Validate
  external input and define IPC limits, timeout, cancellation, and failure paths.
- **QML** — Use typed properties, explicit inputs, and qualified access.
  Prefer bindings for ongoing updates and account for binding replacement.
  Give timers, animations, and deferred handlers teardown paths. Keep visual
  state in QML and shared policy with its owner. Document necessary dynamic
  Plasma access. Verify generated `qmldir`, plugin, and named `.qmltypes`
  metadata and test host-dependent modules in their intended host.
- **Build and tests** — Scope targets and flags. Declare generated dependencies
  and preserve PIC, AUTOMOC, and host symbol requirements. Review build vs
  runtime dependency scope and affected CI, Docker, Nix, and packaging when
  dependencies change. Quote shell paths, propagate errors, and isolate test
  state. Test production logic and relevant boundary, failure, and teardown
  cases with bounded waits and isolated D-Bus sessions. Source contracts
  complement live QML and Wayland checks.
- **Comments** — Explain non-obvious workarounds, ownership, timing, and
  cross-component state beside the implementation. Record the authoritative
  state and the failure that removing the constraint would recreate.
