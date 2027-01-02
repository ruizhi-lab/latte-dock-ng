---
name: latte-release
description: Use when preparing, validating, or publishing an explicitly requested Latte Dock NG release through GitHub workflows.
---

# Latte release

Verify explicit authorization for each Git and publication mutation.

1. Clean `main`, matching untagged `X.Y.Z` in `CMakeLists.txt` and `default.nix`,
   unused tag. Never Read whole `CHANGELOG.md`: Grep `## [vX.Y.Z]`/`[Unreleased]`, read
   only that section (~60 lines), review `git log <prev-tag>..HEAD --oneline`; write
   concise English `## [vX.Y.Z]` (features/fixes). Handbook gate: cover user-visible
   changes in `en` + affected locales and `<select>` per
   [help gate](../../../docs/release-workflow.md#help-documentation-gate) (only that
   section; parity in `docs/help/README.md`); run `handbookdocumenttest` in candidate.
2. GCC and Clang Release builds/tests with `-DVERSION=X.Y.Z`
   (`cmake --preset gcc-release -DVERSION=X.Y.Z && cmake --build --preset gcc-release && ctest --preset gcc-release`,
   `clang-release` likewise) plus QML checks.
3. Push candidate to `main` (or `build.yml` manual `release_version=X.Y.Z` only if
   override needed). Follow **Build** → **Automatic Release** → **Release**; check at
   milestones without tight loops/full-log downloads; stop if user says not to wait.
4. Verify: tag commit == validated `main` commit; candidate asset set matches the
   candidate record / workflow `release-version.py verify` result; notes body has matching
   `CHANGELOG.md` section + comparison link; APT and Gentoo repos updated. Edit notes
   only — never move tags or replace assets.

Retries/manual recovery (`release_tag`, `source_sha`, `build_run_id` matching the
candidate record) and overlay token failures: read only that section of
`docs/release-workflow.md`.

## Helper script

`scripts/release_preflight.py` (Python stdlib, path relative to this skill dir):
read-only local check for step 1 — reuses `scripts/release-version.py` to verify
CMake/default.nix version match and single non-empty `CHANGELOG.md` section,
branch `main`, clean `git status`, and unused local `vX.Y.Z` tag; reports previous
tag and commit count since it. Never mutates git or remote; does not replace steps 2–4.
