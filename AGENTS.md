# Latte Dock NG

- **Git** — On `main`, commit and push each need explicit authorization.
  Repository admins may authorize direct push to `main` without a PR. On other
  branches, requested changes may be committed and pushed after verification.
  Preserve published history, announce branch switches, and obey remote checks
  unless bypass is authorized. Tags and other remote mutations need separate
  authorization.
- **Scope and writing** — Reuse logic, trace consumers before removal, avoid
  unrelated cleanup. Use English for source, base docs, commits and release
  notes; localize translations and omit attribution trailers. Docs describe
  current behavior and reusable procedures; release notes go in `CHANGELOG.md`,
  incident archaeology stays in Git/issue history.
- **Verification** — Run relevant checks and report skips. Code/build changes
  need clean GCC and Clang builds, tests and QML checks; retest runtime on
  Plasma. Docs need accuracy, link and whitespace checks. After two consecutive
  failed fixes, stop editing and report the root cause.

## Read on demand

- [Architecture overview](docs/architecture-overview.md) and [contracts](docs/architecture-contracts.md).
- Skills: [code changes](.agents/skills/latte-code-changes/SKILL.md), [runtime retest](.agents/skills/latte-runtime-retest/SKILL.md),
  [release](.agents/skills/latte-release/SKILL.md), [translations](.agents/skills/latte-translations/SKILL.md),
  [performance](.agents/skills/latte-performance/SKILL.md).
