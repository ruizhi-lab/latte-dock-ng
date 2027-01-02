# Latte Dock NG

- **Git** — On `main`, commit and push each need explicit authorization.
  Admins may authorize direct push to `main` without a PR. On other branches,
  requested changes may be committed and pushed after verification. Preserve
  published history, announce branch switches, and obey remote checks unless
  bypass is authorized. Tags and other remote mutations need separate authorization.
- **Scope and writing** — Reuse logic, trace consumers before removal, avoid
  unrelated cleanup. Use English for source, base docs, commits and release
  notes; localize translations and omit attribution trailers. Docs describe
  current behavior and reusable procedures; release notes go in `CHANGELOG.md`,
  incident archaeology stays in Git/issue history.
- **Verification** — Code/build changes need GCC and Clang debug builds and
  tests; QML changes also need QML lint checks. Shell/packaging changes need
  script tests and ShellCheck. Desktop runtime changes need a Plasma retest;
  docs need accuracy, link and whitespace checks. Report skips. After two
  consecutive failed fixes, stop editing and report root cause.

## Read on demand

Read only matching sections and load only the matching skill (never all).
- [Overview](docs/architecture-overview.md) · [Contracts](docs/architecture-contracts.md)
  (read relevant section) · [Runtime guide](docs/runtime-retest-guide.md).
- Skills: [code](.agents/skills/latte-code-changes/SKILL.md) (C++/QML/build),
  [runtime](.agents/skills/latte-runtime-retest/SKILL.md) (Plasma session checks),
  [release](.agents/skills/latte-release/SKILL.md) (releases only),
  [translations](.agents/skills/latte-translations/SKILL.md) (`po/`, `docs/help/`),
  [performance](.agents/skills/latte-performance/SKILL.md) (A/B benchmarks).
  Skill helper scripts live in each skill's `scripts/` subdirectory.
