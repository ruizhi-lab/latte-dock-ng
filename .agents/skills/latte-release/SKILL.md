---
name: latte-release
description: Prepare, validate, and publish an explicitly requested Latte Dock NG release through the repository's versioned GitHub workflows.
---

# Latte release

Read the [release workflow](../../../docs/release-workflow.md#prepare-and-publish-a-release).
The repository's commit, push, and publication authorization rules apply to
each mutation.

1. Check the intended version, current `main`, and existing tags and releases.
   Add or review the matching English `CHANGELOG.md` section. Before building
   the release candidate, review all user-visible changes since the previous
   release, complete the [English handbook and affected translations](../../../docs/help/README.md),
   and verify the wording against the candidate UI. Apply the
   [help gate](../../../docs/release-workflow.md#help-documentation-gate) and run
   `handbookdocumenttest`. Record skipped verification in the release notes.
2. Build and test both `gcc-release` and `clang-release` for the candidate
   version. Use the documented version override and keep source defaults
   unless the task explicitly changes them. When desktop verification is in
   scope, use the [runtime retest skill](../latte-runtime-retest/SKILL.md).
3. Dispatch Build on `main` with `release_version=X.Y.Z`. Follow the candidate,
   Automatic Release, and Release runs through completion. The pipeline
   binds packages to the source SHA and creates the annotated tag. Use the
   guide's retry path and its existing successful candidate record when
   publication fails after Build.
4. Verify the published tag points to the validated SHA, the download assets
   and repository jobs succeeded, and the release body has the changelog
   section and comparison link. Update an existing release's notes by
   editing its body, preserving its tag and package assets.
