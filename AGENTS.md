# Latte Dock NG

Repository-wide rules for all agents. Keep component invariants beside their
code and use the references below when relevant.

## Always apply

- **Git** — On `main`, commit and push need explicit authorization. A request
  for both authorizes both after verification. A request for one authorizes only
  that operation. On other branches, explicitly requested implementations may
  be committed and pushed after verification. Preserve published history and
  announce branch switches. Release tags and other remote mutations require
  separate authorization. Retry GitHub network failures via the local proxy.
  Follow remote PR and required-check rules unless explicitly authorized to bypass them.
- **Writing and scope** — Use English for source, base documentation, commits,
  and release notes. Keep translations localized. Omit `Co-Authored-By`,
  `Signed-off-by`, and similar attribution trailers. Reuse existing logic,
  avoid unrelated cleanup, and trace consumers before removing code.
- **Verification** — Run relevant checks after changes and report skips.
  Code/build changes require affected GCC and Clang builds with zero warnings
  and errors, tests, and QML checks. Retest runtime changes on Plasma. Check
  accuracy, links, and whitespace for docs-only edits. After two consecutive
  failed fixes for one issue, stop editing and provide a root-cause analysis.
- **Help** — Update [help and affected translations](docs/help/README.md) in
  the same change as user-visible behavior and run `handbookdocumenttest`.

## Read on demand

- **Architecture, lifecycle, or integration** — See the [overview](docs/architecture-overview.md).
- **State ownership, editor presets, blueprint, or popup positioning** — See
  the [architecture contracts](docs/architecture-contracts.md).
- **Code, tests, build, packaging, or user help** — Read
  [latte-code-changes](.agents/skills/latte-code-changes/SKILL.md).
- **Desktop runtime, clean quit, or crash retest** — Read
  [latte-runtime-retest](.agents/skills/latte-runtime-retest/SKILL.md).
- **Explicit release request** — Read
  [latte-release](.agents/skills/latte-release/SKILL.md).
- **Deferred work** — See the [modernization queue](docs/modernization-execution-queue.md).
