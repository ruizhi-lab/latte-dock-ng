---
name: latte-release
description: Use when preparing, validating, or publishing an explicitly requested Latte Dock NG release through the repository's versioned GitHub workflows.
---

# Latte release

Follow the [release workflow](../../../docs/release-workflow.md#prepare-and-publish-a-release).
Verify authorization for each Git and publication mutation.

1. Check matching `X.Y.Z` in `CMakeLists.txt` and `default.nix`, clean `main`,
   unused tag, and concise English `## [vX.Y.Z]` in `CHANGELOG.md` (features/fixes only; no test reports).
   Review user-visible changes since previous tag; complete English handbook and
   affected locales per the [help gate](../../../docs/release-workflow.md#help-documentation-gate),
   run `handbookdocumenttest`.
2. Run GCC and Clang Release builds/tests with `-DVERSION=X.Y.Z`, plus QML checks.
3. Commit candidate and push `main` (or pass `release_version=X.Y.Z` on a manual
   Build dispatch only if an override is explicitly needed). Follow **Build** →
   **Automatic Release** → **Release** to completion; retry failed publication via
   Release's documented manual inputs matching candidate record. Check status at
   milestones without tight watch loops or repeated full-log downloads; stop
   watching if user says not to wait.
4. Verify tag commit == validated `main` commit, 7 release assets, changelog body
   and comparison link, APT suites and Gentoo overlay on the live repos. Fix notes
   via release edit only — never move tags or replace validated assets.
