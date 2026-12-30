# Self-update: file names and update.json

What the in-app updater (`Source/AppUpdater.cpp`, `Source/UpdateManifest.h`) reads. Every installed copy depends on both, so neither may change shape.

## Artifact names

The app builds the name of the file to download (`downloadFileName` in `Source/VersionUtils.h`) as:

```
FlowtoysUpdater-<os>-<version>.<extension>
      os        = osx | win-x64 | linux
      extension = whatever update.json declares (zip by default)
```

The CMake project version, the git tag (`v<version>`), the CI artifact names and `update.json` must agree on `<version>`. CI checks that the tag matches the CMake version. A release has `FlowtoysUpdater-osx-x.y.z.zip` and `.pkg`, `FlowtoysUpdater-win-x64-x.y.z.exe` and `FlowtoysUpdater-linux-x.y.z.zip`.

### Names without a version

A GitHub Release also has a copy of each file without the version in its name, made by `scripts/unversioned-copies.sh` in both the release workflow and `scripts/release-mac.sh`. Releases up to 1.4.1 don't have them. The names never change, so these links always give the newest release's files:

- `https://github.com/flowtoys-inc/FlowtoysUpdater/releases/latest/download/FlowtoysUpdater-osx.pkg`
- `https://github.com/flowtoys-inc/FlowtoysUpdater/releases/latest/download/FlowtoysUpdater-osx.zip`
- `https://github.com/flowtoys-inc/FlowtoysUpdater/releases/latest/download/FlowtoysUpdater-win-x64.exe`
- `https://github.com/flowtoys-inc/FlowtoysUpdater/releases/latest/download/FlowtoysUpdater-linux.zip`

They are for people and web pages. The app never asks for them, and they don't go in `update.json` or on the update server. A link gives a 404 from the moment a new release is created until its files are attached.

## update.json

```jsonc
{
  "version": "1.2.0",            // latest version; compared against the running app
  "testing": false,               // true = release builds ignore this file (staging flag)
  "changelog": ["...", "..."],   // lines for the latest version
  "archives": [                   // older versions, newest last; only those ≥ the running version are shown
    { "version": "1.1.9", "changelog": ["..."] }
  ],
  // Per-OS: if <os>Installer is non-empty, the updater downloads
  // FlowtoysUpdater-<os>-<version>.<osInstaller> and runs it as an installer.
  // Otherwise it downloads ...<osExtension> (default "zip") and replaces itself.
  "osxInstaller": "pkg", "winInstaller": "exe", "linuxInstaller": "",
  "osxExtension": "zip", "winExtension": "zip", "linuxExtension": "zip",
  // Read by clients after 1.2.1 (Source/UpdateManifest.h); older ones ignore it.
  // One entry per artifact of the latest version, keyed by exact file name.
  // The downloaded file must have this size in bytes and this sha256 (lowercase hex).
  "files": {
    "FlowtoysUpdater-osx-1.3.0.pkg": { "size": 12345678, "sha256": "…" },
    "FlowtoysUpdater-osx-1.3.0.zip": { "size": 12345678, "sha256": "…" },
    "FlowtoysUpdater-win-x64-1.3.0.exe": { "size": 12345678, "sha256": "…" },
    "FlowtoysUpdater-linux-1.3.0.zip": { "size": 12345678, "sha256": "…" }
  }
}
```

Keys are read in `AppUpdater::run()`; the `files` check runs in `AppUpdater::finished()` before anything is installed. A download with no `files` entry, or one that doesn't match, is refused, and the user gets the manual-download link. Clients after 1.2.1 fetch `update.json` and installers over HTTPS from `updater.flowtoys.com/fusion/`. 1.2.1 and older fetch the same files over plain HTTP from `flow-toys.com/fusion/` and check only that a download is at least 1 MB; that address is compiled into them, so it must keep serving.

## Zip updates on Linux

`juce::ZipFile` drops file modes, so `UnzippedApp::copyInto` makes the new executable runnable again. The 1.3.0
and 1.4.0 Linux builds can't update themselves (no HTTPS), so their users download 1.4.1 or later by hand.
