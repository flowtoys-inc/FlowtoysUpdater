# Releasing the macOS files from a Mac

The release workflow ([RELEASING.md](RELEASING.md)) builds all three platforms on GitHub. When its macOS job can't get a runner, the Windows and Linux files may be built while the Mac files never are, and the publish step (which needs all three jobs) is skipped. That left the 1.4.0 release with no files: run [49918823667](https://github.com/flowtoys-inc/FlowtoysUpdater/actions/runs/49918823667)'s macOS job sat waiting for a runner. `scripts/release-mac.sh` does the macOS job on your Mac instead, and attaches what's missing.

```sh
git fetch origin tag v1.4.1
git switch --detach v1.4.1
git submodule update --init --recursive
scripts/release-mac.sh 1.4.1 --dry-run     # everything but the upload
scripts/release-mac.sh 1.4.1               # the same, then gh release upload
```

It only works on tags that contain the script, so releases after 1.4.0. The checkout has to be a clean copy of the tag, so the script that runs is that tag's own.

## What it does

1. **Refuses to start** unless all of these hold:
   - the tag `v<version>` is on GitHub and in this checkout, at the same commit
   - `CMakeLists.txt` at the tag says the same version
   - HEAD is the tag, with no changes and no untracked files (ignored files like `build/` are fine), and the submodules are at the tag's commits
   - the GitHub Release exists, and doesn't already have the macOS files (unless `--clobber`)
   - there is exactly one valid **Developer ID Application** and one **Developer ID Installer** identity for team `YLHB8LP34S` in the keychain (`security find-identity -v`)
   - the notarytool keychain profile works (`xcrun notarytool history --keychain-profile <name>`)
   - if the Windows or Linux file is missing from the release, the tag's release run still has it as an artifact (downloaded now, into `build/release-mac-<version>/other/`)
2. **Builds** a universal Release in `build/release-mac-<version>/build` from scratch and checks that the app prints `FlowtoysUpdater <version>` and contains arm64 and x86_64.
3. **Signs, packages, notarizes, staples and verifies** with `scripts/macos-release.sh`. That is the script the release workflow's macOS job runs, so the files come out the same and have the same names: `FlowtoysUpdater-osx-<version>.zip` and `.pkg`, in `build/release-mac-<version>/dist`.
4. **Checks the files to upload** the way a user's Mac will: it unzips the app and runs `spctl --assess` on it, expecting `source=Notarized Developer ID`, plus `stapler validate` and team `YLHB8LP34S`. It runs `spctl --assess --type install` and `stapler validate` on the pkg. Any failure stops it before the upload.
5. **Uploads** with `gh release upload`. It looks at the release again first: a macOS file that appeared meanwhile stops it, unless `--clobber`. Then it uploads the macOS files, and in a second call any missing Windows and Linux files. Those are never replaced, even with `--clobber`.

With `--dry-run` it does steps 1 to 4 and prints what it would upload.

| Option | |
|---|---|
| `--dry-run` | everything but the upload |
| `--clobber` | replace macOS files already attached to the release |
| `--notary-profile <name>` | the notarytool keychain profile (default `$FTU_NOTARY_PROFILE`, else `flowtoys`) |
| `--run-id <id>` | the run to take missing Windows/Linux files from (default: the Release Please run on the tag's commit) |

It needs `gh` logged in with write access to the repo (`gh auth status`), and Xcode. CI builds with the `macos-26` runner image's Xcode, so use Xcode 26 where you can (the flowtoys VM has 26.6). The script prints the Xcode version it builds with.

After uploading, carry on with [RELEASING.md](RELEASING.md) step 5 (hardware smoke test) and step 6 (publish to `fusion/`).

## One-time setup

**Certificates.** Both Developer ID identities in your login keychain: see [Getting the certificates](RELEASING.md#getting-the-certificates-one-time). Check with `security find-identity -v`.

**Notarization profile.** notarytool keeps the Apple ID's app-specific password in your keychain under a profile name, so it never goes in the repo, on a command line or in a log:

```sh
xcrun notarytool store-credentials flowtoys --apple-id <your Apple ID> --team-id YLHB8LP34S
# prompts for the app-specific password (account.apple.com → Sign-In and Security → App-Specific Passwords)
xcrun notarytool history --keychain-profile flowtoys   # should list past submissions
```

Use another name if you like and pass `--notary-profile <name>`, or set `FTU_NOTARY_PROFILE`. If the profile is missing, the script stops before building and prints these commands.

## Why the steps are shared with CI

`.github/workflows/release.yml`'s macOS job calls `scripts/macos-release.sh build|sign|package|notarize|verify`, the same script the local command calls. The job's steps and their conditions are unchanged; only their bodies moved into the script. The job still decides what is available (`HAVE_SIGNING`, `HAVE_INSTALLER_SIGNING`, `HAVE_NOTARIZATION`) and still imports the `.p12` into a temporary keychain in its own step. The script reads those same switches. The differences:

| | CI | local |
|---|---|---|
| identities | `Developer ID Application` / `Installer`, the only ones in the temporary keychain | the full names for team `YLHB8LP34S`, since a login keychain can hold others |
| notarytool auth | `NOTARY_APPLE_ID`, `NOTARY_PASSWORD`, `NOTARY_TEAM_ID` secrets | `NOTARY_KEYCHAIN_PROFILE` |
| installer cert missing | warns, ships an unsigned pkg | refuses |
| extra checks | none | `--version`, architectures, Gatekeeper on the zip's app and the pkg |

## Tests

`Tests/scripts/release_mac_tests.sh` runs both scripts against a throwaway git repo with a local bare repo as "GitHub", and stubs for `gh`, `security`, `xcrun`, `codesign`, `cmake` and the rest (`Tests/scripts/stubs/fake`, which logs every call). It covers every refusal, the dry run, the upload and `--clobber` rules, and the CI paths of the shared steps. ctest runs it on every build leg but Windows, and the lint job runs shellcheck on the scripts. Run `TEST_BASH=/bin/bash Tests/scripts/release_mac_tests.sh` to check macOS's bash 3.2 too.

The stubs can't show that Apple accepts a submission or that Gatekeeper passes a real download. Check that with a dry run, and with [Verifying a signed build](RELEASING.md#verifying-a-signed-build) on the uploaded files.
