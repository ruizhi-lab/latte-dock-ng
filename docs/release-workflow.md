# Release workflow

This document describes the project release pipeline and the current status of
its package repositories. RPM repository setup details are in
[`third-party-rpm-repositories.md`](third-party-rpm-repositories.md); Debian
and Ubuntu APT setup is in [`debian-apt-repository.md`](debian-apt-repository.md).

Debian stable and Fedora are priority support targets. The Build workflow
defines the distro verification matrix. Its Fedora image uses the
`FEDORA_VERSION` argument in `docker/Dockerfile.fedora`. Review the container
and package metadata when advancing a distro target. Mageia CI follows Cauldron
because issue [#61](https://github.com/ruizhi-lab/latte-dock-ng/issues/61)
reports a taskbar failure on Mageia 11, so Mageia 10 is not the validation
target.

## Help documentation gate

Handbook content and translation updates can be batched until release
preparation. Before dispatching a release build, review the
[offline handbook](help/README.md) against every user-visible change since the
previous release. Complete the English guide and all affected supported language
pages, along with the language `<select>` entries. Check descriptions against the
candidate UI, including settings, dialogs, Advanced-mode visibility, copies and
clones, and launcher sharing. Verify English fallback for locales without a
supported translation. Run `handbookdocumenttest` with the release autotests
and include the completed handbook in the candidate commit.

## Prepare and publish a release

1. Push the intended source changes to `main`. Add a non-empty English
   `## [vX.Y.Z]` section to `CHANGELOG.md` for the intended version, summarizing
   user-visible changes, fixes, and any skipped verification. Refresh
   `flake.lock` when advancing the pinned Nix dependencies. A release
   does not require changing the default versions in `CMakeLists.txt` or
   `default.nix`.
2. In GitHub Actions, select **Build → Run workflow**, choose **main**, and
   supply `release_version`, for example `1.2.56` (without `v`). The CLI
   equivalent is:
   ```bash
   gh workflow run build.yml --ref main -f release_version=1.2.56
   ```
   The input must be a stable `X.Y.Z` version. CI uses it for the application,
   native packages, Nix derivations and the versioned Gentoo recipe. The
   source checkout's default versions remain unchanged. Ordinary push/PR
   builds continue using the matching CMake and Nix source defaults.
3. The complete `Build` run performs GCC/Clang builds and autotests, QML lint,
   native install/uninstall checks, seven native package build/install checks,
   NixOS flake checks and the versioned Nix package build. Gentoo is validated
   on the maintainer's Gentoo system; Build does not provision a second Gentoo
   environment. The signed APT preflight verifies signatures and indexes
   without publishing.
   Each distro job pulls its base image and builds one verification image
   without cache. Source install/uninstall and native package checks use
   separate containers created from that same image. The Debian stable source
   check also switches the installed version in the same build directory
   and verifies that an unaffected object was reused. The native package
   checks verify ownership of the installed desktop entry.
4. Require tag version to match the validated source version. After every gate
   passes, Build retains the seven packages and a candidate
   record containing the version, source SHA, Build run ID and package SHA256
   checksums. `Automatic Release` reads that record, requires the source to
   still be the current `main` commit, creates its annotated `vX.Y.Z` tag and
   explicitly dispatches `Release`. Tags are never moved. An existing release
   is skipped; an existing tag at another commit cannot be reused. If main
   advances during validation, dispatch a fresh candidate against the new head.
5. `Release` independently verifies the successful Build run, candidate
   identity, package checksums and tag commit. It publishes APT and GitHub
   Release from those same packages. The Gentoo job downloads the final tag
   archive, validates that it is readable, and writes its checksums to the thin
   Gentoo Manifest as a single `DIST` record. It does not install
   Gentoo or compile the ebuild: after the other distro gates pass, it publishes
   the versioned ebuild directly. The overlay update removes older versioned
   ebuilds and keeps `latte-dock-ng-9999.ebuild` byte-for-byte unchanged.
   A new upstream release inherits the latest release ebuild's packaging.
   A rerun of the same release preserves its Gentoo revision.
   Release operations are serialized; an overlay revision change during
   preparation blocks publication. Debian 13 uses `+deb13u1`, Debian testing
   uses `-1`, and Ubuntu uses `-1ubuntu1`.
6. Open the published GitHub Release and verify that its body contains the
   matching section from the validated commit's `CHANGELOG.md`, followed by
   GitHub's generated notes and comparison with the preceding tag. Correct
   missing or inaccurate published notes by editing the release body and
   retaining the comparison link. The tag and package assets stay in place.

Main push builds also retain candidate records and can automatically publish
an as-yet-untagged source default version. The parameterized manual trigger
is the normal way to choose a new release version without editing those defaults.

For retrying publication, run **Release → Run workflow** with `release_tag`,
`source_sha`, and the successful `build_run_id`. These must match the immutable
candidate record. Rerunning a failed Build is also supported; formal publication
always uses a successful run and its validated artifacts. Publication across
GitHub Pages and the Gentoo repository is not transactional: permission,
network or service failures can still require a retry after preflight succeeds.

Source builds from a tag archive retain the development default unless the
packager supplies the tag version: use `cmake -DVERSION=X.Y.Z`, or set
`LATTE_RELEASE_VERSION=X.Y.Z` for `install.sh` and Nix builds. For flakes,
use `--impure` to allow the explicit environment input; pure flake evaluation
keeps the source default. Gentoo passes its `PV` and COPR passes its computed
RPM version to CMake automatically.

Desktop runtime retesting is not a release gate. Use the GitHub Build and
Release workflow results as the authoritative build and package-install
verification for each release candidate.

The release workflow needs the `RUIZHI_OVERLAY_TOKEN` repository Actions
secret. It must be a fine-grained token limited to `ruizhi-lab/gentoo-overlay`
with Contents read/write access. A missing or insufficient token blocks the
release rather than silently skipping the overlay update.

## Repository publication after the tag

- **Fedora, openSUSE Tumbleweed and Mageia COPR:** the GitHub tag webhook
  requests a rebuild. Check each chroot's build and RPM version before using
  it. The [COPR guide](third-party-rpm-repositories.md) describes the version
  macros and rebuild procedure.
- **Debian and Ubuntu APT:** the release workflow publishes the Debian 13
  package to `trixie`, the Debian testing package to `testing`, and the
  Ubuntu-native package to `ubuntu`. Ubuntu 26.04 has older Qt dependencies
  than Debian testing, so these packages must be built natively for each
  distro. The APT signing key is stored only in GitHub
  Actions secrets. The initial repository seed and GitHub Pages deployment
  succeeded; future releases use the same automatic publication job.

The Mageia release package build and container validation target Cauldron,
the development branch for Mageia 11. Mageia 10 stable is not a release
validation target.

## GitHub Actions versions

JavaScript actions in `.github/workflows/` use Node.js 24. The Build workflow
also tests the Pages deployment script with Node.js 24.

| Action | Major | Compatibility |
| --- | --- | --- |
| `actions/checkout` | `v7` | Automatic Release filters for successful builds from this repository's `main`. Gentoo publication uses the overlay token persisted by checkout. |
| `actions/setup-node` | `v7` | Selects Node.js 24 for the release tool tests. |
| `actions/upload-artifact` | `v7` | Package and metadata artifacts retain the default ZIP format and existing artifact names. |
| `actions/download-artifact` | `v8` | Enforces the artifact digest and supports ZIP artifacts from previously validated Build runs. |
| `actions/github-script` | `v9` | Uses its injected GitHub client with the ESM toolkit. APT publication submits the uploaded artifact ID directly to the Pages API and waits for deployment. |
| `actions/upload-pages-artifact` | `v5` | Creates the Pages tar archive and returns its artifact ID. |
| `softprops/action-gh-release` | `v3` | Publishes the verified packages and release notes. |

Before upgrading an action, check its inputs, outputs, runner requirements, and
compatibility with artifacts retained by older Build runs. Verify authentication
for git pushes and workflow checkout restrictions when changing checkout.

## User-visible version verification

Before publication, require the candidate record, package metadata, installed
`latte-dock-ng --version`, and **Configure Latte → Help → About Latte Dock NG**
to report the same `X.Y.Z`. The native package job checks the installed binary,
not only the package filename or package-manager version. Check the About
window manually in English and Chinese during desktop validation.

`KAboutData` in `app/main.cpp` supplies both the About dialog and CLI version
from the configured `VERSION`. Do not add a separate translated or hard-coded
About version. A local Debug install without `LATTE_RELEASE_VERSION` deliberately
uses the source default, which can be older than the latest release tag. For a
release-candidate retest, pass the exact candidate version explicitly, for example:

```bash
LATTE_RELEASE_VERSION=1.2.56 bash install.sh --user --jobs 8 Debug
~/.local/bin/latte-dock-ng-dev --version
```

When checking the About window, verify the running executable belongs to the
installation under test. Rebuild with the exact candidate version when testing
a local checkout.

## Version handling

Do not manually bump package spec versions for each release. The COPR spec
uses the latest `vX.Y.Z` tag to derive the version and commit metadata for
post-release snapshots. Its source archive and extraction directory share
that computed version. The matching versions in `CMakeLists.txt` and
`default.nix` are the source-build defaults. A manual release candidate uses
the Build workflow's `release_version` input.
