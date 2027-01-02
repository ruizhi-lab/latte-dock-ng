# Release workflow

This document describes the project release pipeline. RPM repository setup is
in [`third-party-rpm-repositories.md`](third-party-rpm-repositories.md); Debian
and Ubuntu APT setup is in [`debian-apt-repository.md`](debian-apt-repository.md).

Debian stable and Fedora are priority support targets. The Build workflow
defines the distro verification matrix. Its Fedora image uses the
`FEDORA_VERSION` argument in `docker/Dockerfile.fedora`; Mageia CI and package
validation target Cauldron. Review container and package metadata when advancing
a distro target.

## Help documentation gate

Handbook content and translation updates can be batched until release
preparation. Before pushing a release candidate, review the
[offline handbook](help/README.md) against every user-visible change since the
previous release. Complete the English guide and all affected supported language
pages, along with the language `<select>` entries. Check descriptions against the
candidate UI, including settings, dialogs, Advanced-mode visibility, copies and
clones, and launcher sharing. Verify English fallback for locales without a
supported translation. Run `handbookdocumenttest` with the release autotests
and include the completed handbook in the candidate commit.

## Prepare and publish a release

1. Prepare one candidate commit with the intended source changes and matching,
   untagged `X.Y.Z` in `CMakeLists.txt` and `default.nix`. Locate `## [vX.Y.Z]` or
   `[Unreleased]` in `CHANGELOG.md` with Grep and read only that section (never
   the whole file); review changes with `git log <prev-tag>..HEAD --oneline`.
   Add a non-empty English `## [vX.Y.Z]` section with concise key points only
   (features, behavior changes, fixes) — no verification details or skip reports
   in release notes. Refresh `flake.lock` only when advancing pinned Nix dependencies.
2. Push the candidate to `main` and follow the resulting **Build** run.
   The push uses the version in the commit for the application, native
   packages, Nix derivations and the versioned Gentoo recipe. An untagged
   version on the current `main` commit is eligible for automatic publication
   after validation.
3. Build runs GCC/Clang builds/tests, QML lint (`qmllint-deep.sh --no-baseline` on
   Ubuntu native fallback when Neon mirrors fail), source install/uninstall checks
   (including Debian stable incremental rebuild reuse), seven native package
   build/install checks (desktop entry ownership, binary `--version`), NixOS flake
   and package checks, and signed APT preflight (signature/index verify only, no
   publish). Gentoo is validated on the maintainer's system, not a second CI Gentoo.
   Each distro job builds a fresh verification image without cache and runs source
   and native package checks in separate containers.
4. Require tag version to match the validated source version. After every gate
   passes, Build retains the seven packages and a candidate
   record containing the version, source SHA, Build run ID and package SHA256
   checksums. `Automatic Release` reads that record, requires the source to
   still be the current `main` commit, creates its annotated `vX.Y.Z` tag and
   explicitly dispatches `Release`. Tags are never moved. An existing release
   is skipped; an existing tag at another commit cannot be reused. If main
   advances during validation, follow the Build run for the new head.
5. Release re-verifies Build run, candidate identity, checksums and tag commit;
   publishes APT and GitHub Release from those validated packages. Gentoo downloads
   the final tag archive, checks it is readable and writes a single `DIST` Manifest
   record, updates versioned ebuild (removing older ones, keeping `latte-dock-ng-9999.ebuild`
   byte-identical and inheriting latest ebuild packaging) and preserves existing
   revision on rerun. Release ops are serialized; concurrent overlay revision change
   blocks publication. Debian 13 uses `+deb13u1`, testing `-1`, Ubuntu `-1ubuntu1`.
6. Open the published GitHub Release and verify that its body contains the
   matching section from the validated commit's `CHANGELOG.md`, followed by
   GitHub's generated notes and comparison with the preceding tag. Edit notes for accuracy without
   moving tags or replacing packages, keeping notes concise and the comparison link. The tag and package assets stay in place.

Use the parameterized manual trigger when a new candidate build needs an
explicit version override. It performs the full validation again:

```bash
gh workflow run build.yml --ref main -f release_version=X.Y.Z
```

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
  distro. The APT signing key is stored only in GitHub Actions secrets, and the
  release workflow publishes through the automatic Pages deployment job.

## GitHub Actions versions

JavaScript actions use Node.js 24 (Build's Pages deployment test also uses Node.js 24).
Current majors: `actions/checkout@v7` (overlay token persisted by checkout),
`actions/setup-node@v7`, `actions/upload-artifact@v7` (ZIP format, existing names),
`actions/download-artifact@v8` (digest check, works with v7 ZIPs), `actions/github-script@v9`
(APT passes uploaded artifact ID to Pages API), `actions/upload-pages-artifact@v5`,
`softprops/action-gh-release@v3`. Automatic Release filters successful `main` builds.

Before upgrading an action, check its inputs, outputs, runner requirements, and
compatibility with artifacts retained by older Build runs. Verify authentication
for git pushes and workflow checkout restrictions when changing checkout.

## User-visible version verification

The automatic **Build → Automatic Release → Release** chain is the authoritative
publication path: **Build** validates candidate packages and retains them with a
candidate record, and publication proceeds without any manual desktop check.

Manual About-window verification is optional local validation or post-release
verification, never a pre-publication gate. When performing it, check that the
candidate record, package metadata, installed `latte-dock-ng --version`, and
**Configure Latte → Help → About Latte Dock NG** report the same `X.Y.Z`. The
native package job already checks the installed binary's `--version`, not only
the package filename or package-manager version. You may also check the About
window in English and Chinese on a local release-candidate install or on the
published release.

`KAboutData` in `app/main.cpp` supplies both the About dialog and CLI version
from the configured `VERSION`. Do not add a separate translated or hard-coded
About version. A local Debug install without `LATTE_RELEASE_VERSION` deliberately
uses the source default, which can be older than the latest release tag. For a
release-candidate retest, pass the exact candidate version explicitly, for example:

```bash
LATTE_RELEASE_VERSION=X.Y.Z bash install.sh --user Debug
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
