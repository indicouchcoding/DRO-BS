# Releasing DROBS

A release is one GitHub Actions run. It builds DROBS with update checks on,
then publishes the GitHub Release `drobs-v<version>` with:

- `DROBS-<version>-windows-x64-setup.msi`: the installer.
- `DROBS-<version>-windows-x64.zip`: the portable build, which the updater
  also installs.
- `SHA256SUMS`.
- `manifest.json` and `manifest.json.sig`: the signed update feed. Every
  installed release build of DROBS reads
  `releases/latest/download/manifest.json` when it starts and offers the
  update if it is newer.

## One-time setup: the update signing key

DROBS only installs updates whose `manifest.json` is signed with the key
whose public half is `frontend/data/DROBSPublicRSAKey.pem`. The private half
was created on the maintainer's PC in `Desktop\DROBS-update-signing-key\`
and never leaves it.

1. Open the repository's
   [new Actions secret](https://github.com/indicouchcoding/dro-bs/settings/secrets/actions/new) page.
2. Name: `DROBS_UPDATE_RSA_PRIVATE_KEY`.
3. Secret: the whole of `drobs-update-private-key.pem`, including the
   `BEGIN` and `END` lines.
4. Back the key folder up somewhere safe. If the key is lost, installed
   copies cannot be updated automatically again; users would have to install
   a build with a new key by hand.

Without the secret a release still publishes the installer and ZIP, with a
warning, but no update feed, so nobody is offered it as an update.

## Publishing a release

1. Open **Actions → DROBS Windows build → Run workflow**.
2. Branch: `master`.
3. Release version: the new version, for example `1.1.0`
   (`<major>.<minor>.<patch>`, optionally `-beta.1`). It must be newer than
   every earlier `drobs-v*` release; the run stops at once otherwise.
4. Release notes: what changed, in a sentence or two. They head the release
   page and appear in the in-app update prompt.
5. Run. After about an hour and a half the release appears under
   [Releases](https://github.com/indicouchcoding/dro-bs/releases), marked
   Latest.

Builds from pushes, pull requests and runs without a version are test builds:
they never check for updates, so a test build is never replaced by the last
release.

## How the update installs

The app downloads the release ZIP, checks its size and SHA-256 against the
signed manifest, closes, copies the ZIP's files over the install folder
(asking for administrator rights when it is in Program Files) and starts
again. Settings in `%APPDATA%\drobs` are not touched.
