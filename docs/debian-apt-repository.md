# Debian and Ubuntu APT repository

This workflow publishes Debian packages as a signed APT repository on GitHub
Pages. RPM packages are published through Fedora COPR.

The release workflow publishes these amd64 suites from the matching release
assets:

- `trixie`: Debian 13 package (`+deb13u1`)
- `testing`: Debian testing package
- `ubuntu`: package built natively on Ubuntu 26.04

The public repository URL is `https://ruizhi-lab.github.io/latte-dock-ng/`.
For the signing key, suite selection and package installation, see
[Debian and Ubuntu installation](../INSTALLATION.md#debian-and-ubuntu).

## One-time setup

1. Create a dedicated GPG signing key for this repository. Do not reuse a
   personal or package-signing key. For example:

   ```bash
   gpg --quick-generate-key "Latte Dock NG APT Repository" rsa4096 sign 0
   gpg --list-secret-keys --keyid-format long
   gpg --armor --export-secret-keys KEY_ID
   ```

   Copy the armored private key output locally; never commit it or post it in
   an issue or chat. A passphrase is recommended.

2. In GitHub, open **Settings → Secrets and variables → Actions** for this
   repository and add:

   - `APT_SIGNING_PRIVATE_KEY`: the complete armored private key
   - `APT_SIGNING_PASSPHRASE`: the key passphrase; this may be empty only if
     the dedicated key was deliberately created without one

3. Run **Actions → Publish APT Repository → Run workflow**. Set
   `release_tag` to an existing release tag with packages for all three
   suites. This seeds `gh-pages` with the DEBs and signed indexes.

4. Open **Settings → Pages** and set **Build and deployment → Source** to
   **GitHub Actions**. The publisher deploys a Pages artifact after updating
   `gh-pages`; a branch-source deployment would not be triggered by the
   workflow's `GITHUB_TOKEN` push. Wait for the workflow's Pages deployment to
   finish. The public repository URL above should then serve `dists/` and
   `pool/`.

5. Verify that the public key file is reachable at
   `https://ruizhi-lab.github.io/latte-dock-ng/latte-dock-ng-archive-keyring.gpg`
   before announcing the repository.

Pushes to `main` verify signed APT indexes in a temp dir without deploying; missing
signing key or failed preflight blocks Build. Tagged release publishes the same
validated DEBs and blocks Release on deployment failure. The workflow also accepts
an existing release tag to republish manually.
