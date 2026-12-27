# Latte Dock NG

- **Git** — On `main`, commit and push each need explicit authorization.
  A repository administrator may authorize a direct push to `main` without a PR.
  On other branches, requested implementations may be committed and pushed
  after verification. Preserve published history, announce branch switches,
  and follow applicable remote checks unless explicitly authorized to bypass them.
  Tags and other remote mutations require separate authorization.
- **Scope and writing** — Reuse existing logic, trace consumers before removal,
  and avoid unrelated cleanup. Use English for source, base docs, commits, and
  release notes. Localize translations and omit attribution trailers. Keep docs
  focused on current behavior and reusable procedures; put release notes in
  `CHANGELOG.md` and leave incident archaeology in Git/issue history.
- **Verification** — Run relevant checks and report skips. Code and build
  changes need clean GCC and Clang builds, tests, and QML checks. Retest runtime
  changes on Plasma. For docs, check accuracy, links, and whitespace. After
  two consecutive failed fixes, stop editing and report the root cause.

## Read on demand

- [Architecture overview](docs/architecture-overview.md) and
  [contracts](docs/architecture-contracts.md) for component and UI invariants.
- [Code changes](.agents/skills/latte-code-changes/SKILL.md) for implementation.
- [Runtime retest](.agents/skills/latte-runtime-retest/SKILL.md) for Plasma tests.
- [Release](.agents/skills/latte-release/SKILL.md) for an explicit release request.
- [Translations](.agents/skills/latte-translations/SKILL.md) for UI `.po` and offline
  helper guide updates, terminology fallbacks, and local LLM translation checks.
- [Performance validation](.agents/skills/latte-performance/SKILL.md) for
  profiling and regression checks.
