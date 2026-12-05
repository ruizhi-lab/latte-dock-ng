---
name: latte-release
description: Prepare, validate, and publish an explicitly requested Latte Dock NG release through the repository's versioned GitHub workflows.
---

# Latte release

Follow the [release workflow](../../../docs/release-workflow.md#prepare-and-publish-a-release).
Check authorization for each Git and publication mutation.

1. Verify the version, current `main`, existing tags, and English changelog.
   Complete the English handbook and affected translations against all
   user-visible changes since the previous release. Follow the
   [help gate](../../../docs/release-workflow.md#help-documentation-gate)
   and run `handbookdocumenttest`.
2. Build and test GCC and Clang Release with the candidate version override.
   Record skipped verification in the notes.
3. Dispatch Build on `main` with `release_version=X.Y.Z` and follow Build,
   Automatic Release, and Release through completion. Follow the documented
   retry path if publication fails.
4. Verify tag SHA, packages, repository publication, changelog, and comparison
   link. Edit published notes without changing the tag or assets.
