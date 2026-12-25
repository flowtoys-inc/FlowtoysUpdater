# FlowtoysUpdater — notes for Claude sessions

Desktop firmware updater for flowtoys LED props (JUCE 9, CMake, USB HID). GPLv3.

Read [`brain/README.md`](brain/README.md) first; it routes to the docs and key source files. Docs under `brain/` change in the same PR as the code they describe.

## Build

```bash
git submodule update --init                # JUCE + hidapi under ThirdParty/, pinned
cmake -B build -DCMAKE_BUILD_TYPE=Debug    # add -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" for universal
cmake --build build --parallel
ctest --test-dir build --output-on-failure # Catch2 unit tests
```

If only Command Line Tools are selected on the machine, prefix with
`DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer` (adjust to the installed Xcode; sudo-free).

## Hard constraints (backward compatibility)

- **Never change**: the HID protocol ([`brain/HID-PROTOCOL.md`](brain/HID-PROTOCOL.md)), the `.fwimg` format, USB VID/PIDs, the artifact naming contract `FlowtoysUpdater-{osx|win-x64|linux}-<version>.<ext>`, product name `FlowtoysUpdater`, bundle id `com.benkuper.flowtoysupdater`, or the firmware cache location. Fielded 1.x installs depend on all of these.
- Firmware comes over HTTPS from `updater.flowtoys.com/firmware/` (`Source/FirmwareCatalog.h`). Self-update reads `update.json` and `/fusion/app/` over HTTPS from `updater.flowtoys.com/fusion/` (`Source/UpdateManifest.h`), the same bucket objects that fielded installs still read as `http://flow-toys.com/fusion/*`; keep that serving. App Transport Security is on: don't add `NSAllowsArbitraryLoads` back.
- The version number lives ONLY in `CMakeLists.txt` `project(VERSION)`, bumped by release-please (never by hand); release tags `vX.Y.Z` must equal it (CI enforces).

## Workflow

- Org-wide rules: `flowtoys-inc/dev-standards` (`CLAUDE.md`, `CONTRIBUTING.md`); this file wins where they conflict. `pr-checks.yml` and the release-please job call its reusable workflows, pinned to a release SHA; the build matrix and clang-format stay local.
- PR titles are Conventional Commits (CI checks); PRs are squash-merged.
- Format with `uvx clang-format@23.1.3 -i Source/*.cpp Source/*.h Tests/*.cpp Tests/*.h`; CI fails on any diff. Build with `-DFLOWTOYS_WARNINGS_AS_ERRORS=ON` before pushing (CI does).
- Runners are pinned to the newest GA images. The shipped Linux binary is built in an `ubuntu:22.04` container on purpose (glibc only works forward); don't move that to a newer distro.

- `master` is the only long-lived branch (the old `modernize` integration branch was merged in for 1.2.0 and retired). All work lands via squash-merged PRs from feature branches into `master`.
- GitHub Actions are pinned to commit SHAs (version in a trailing comment); dependabot maintains pins + submodules.

## Cloud sessions

In a Claude Code cloud session, `scripts/cloud-setup.sh` (the environment's setup script, and the `SessionStart` hook in `.claude/settings.json`) installs what the Linux checks need; [`brain/cloud-sessions.md`](brain/cloud-sessions.md) has the environment settings and the limits. It reads the apt packages and the clang-format pin from `.github/workflows/build.yml`: when you change either there, update the script's `FALLBACK_*` copy too (a test fails until you do). A green build in a cloud session is GCC 13 on Ubuntu 24.04, which no CI leg uses, so it never replaces CI.

## Session titles

Title each Claude session by its task's state, so the sidebar shows where every task stands, and retitle the session whenever the state changes:

| State | Session title |
|---|---|
| A session is working on it | `🔨 <task name>` |
| A product or design question waits on someone | `❓ <task name>` |
| Merged, waiting for a hardware check on real props (see Testing limits) | `⏳ verify · <task name> · #<PR>` |
| Checked and done | `✅ <task name>` |

A failed hardware check sends the task back to `🔨`, and its fix goes in a new PR.

## Testing limits

Anything touching `hid_*` or the flash state machine cannot be verified without physical props (Capsule 2.0 / Vision). Say so explicitly rather than claiming verification. The state machine (`PropSession`) is unit-tested against a simulated bootloader (`Tests/FakeBootloader.h`): when a real prop does something new, teach the fake first, then write the test. Those tests are necessary but not sufficient; the hand-off still applies. UI can be walked without hardware via Cmd+N (Debug builds). The command line (`--version`, `--list`) runs without props; never run `--flash` on a machine with a prop plugged in unless that flash is the point. The firmware download path can be verified live — `https://updater.flowtoys.com/firmware/index.json` serves the full catalog.
