---
name: latte-release
description: Use when preparing, validating, or publishing an explicitly requested Latte Dock NG release through the repository's versioned GitHub workflows.
---

# Latte release

Follow the [release workflow](../../../docs/release-workflow.md#prepare-and-publish-a-release).
Check authorization for each Git and publication mutation.

1. Verify the matching version in `CMakeLists.txt` and `default.nix`, current
   `main`, existing tags, and the English changelog. Complete the English
   handbook and affected translations against all user-visible changes since
   the previous release. Follow the
   [help gate](../../../docs/release-workflow.md#help-documentation-gate)
   and run `handbookdocumenttest`.
2. Build and test GCC and Clang Release with the candidate version override.
   Record skipped verification in the notes.
3. Push the candidate to `main`; when an explicit version override is needed,
   dispatch Build on `main` with `release_version=X.Y.Z`. Follow Build,
   Automatic Release, and Release through completion. Follow the documented
   retry path if publication fails. During long-running jobs, avoid repeated
   status polling and full-log downloads that return unchanged state. Check at
   meaningful milestones or wait for user feedback instead of maintaining a
   watch loop, and stop the watch when the user asks not to wait.
4. Verify tag SHA, packages, repository publication, changelog, and comparison
   link. Edit published notes without changing the tag or assets.
