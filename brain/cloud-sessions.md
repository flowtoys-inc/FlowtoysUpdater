# Claude Code cloud sessions

How a [Claude Code cloud session](https://code.claude.com/docs/en/claude-code-on-the-web) (claude.ai/code)
gets ready to run this repo's Linux checks, what to enter in the environment's settings, and what such a
session still can't do. The work is done by [`scripts/cloud-setup.sh`](../scripts/cloud-setup.sh); its
tests are `Tests/scripts/cloud_setup_tests.sh` (in ctest as `cloud_setup_script`). Its submodule step is
[`scripts/project-setup.sh`](../scripts/project-setup.sh), which also serves [your own
machine](#on-your-own-machine) (`Tests/scripts/project_setup_tests.sh`, `project_setup_script`).

## Environment settings

Create one environment for this repo with these settings.

| Setting | Value |
|---|---|
| Network access | **Limited**, with package managers allowed |
| Extra allowed domains | `updater.flowtoys.com` only. No check needs it; it lets a session read the live firmware catalog (`/firmware/index.json`) and `update.json`. Leave it out and everything below still passes. |
| Environment variables | none |
| Secrets | none |
| Setup script | the five lines below |

```bash
#!/bin/bash
for d in FlowtoysUpdater flowtoysupdater .; do
  if [ -f "$d/scripts/cloud-setup.sh" ]; then exec bash "$d/scripts/cloud-setup.sh"; fi
done
echo "no clone with scripts/cloud-setup.sh here; the SessionStart hook sets the session up"
```

The setup script starts in the folder above the clone, so it only finds and runs the repo's own script.
A branch from before this script existed has nothing to run, and the session still starts.

## How a session gets ready

`scripts/cloud-setup.sh` runs twice, and the second run normally has nothing to do:

1. **When the environment is built** (no argument), from the setup script above. The result is cached
   with the environment. A failed step makes it exit 1, which shows in the environment's setup log.
2. **At each session start or resume** (`--session`), from the `SessionStart` hook in
   [`.claude/settings.json`](../.claude/settings.json). Unless `CLAUDE_CODE_REMOTE` is `true` it only
   checks out missing submodules ([below](#on-your-own-machine)). It names any failed step and still
   exits 0, so a session always starts. It repairs whatever the cached environment lacks, for example after a branch
   changed a pin.

Each step checks first and skips what is done:

| Step | What it installs | Version comes from |
|---|---|---|
| apt packages | every package an `apt-get install` in `.github/workflows/build.yml` names (JUCE's X11, font, audio and curl headers, libusb and udev, ninja, ccache, xvfb) | `build.yml` |
| uv | links `uv` and `uvx` into `/usr/local/bin`; installs uv into `/opt/flowtoys-cloud` only if the image has none | not pinned |
| clang-format | `/usr/local/bin/clang-format`, ahead of the image's own | the `clang-format==` pin in `build.yml` |
| shellcheck | `/usr/local/bin/shellcheck` from PyPI's `shellcheck-py` | not pinned (CI uses its runner image's) |
| git submodules | JUCE and hidapi | the commits the repo pins |
| dev-standards | `~/.claude/CLAUDE.md`, only when that file is missing; 30 s limit, a failure only warns | `main` of `flowtoys-inc/dev-standards` |

Tools are linked into `/usr/local/bin`, so a later non-login shell finds them. `scripts/cloud-setup.sh
--plan` prints what it would install and changes nothing. With no clone in reach the script uses a
built-in copy of the package list and the clang-format pin; a test fails when that copy and `build.yml`
differ, so update `FALLBACK_*` in the script when you change either in `build.yml`.

## On your own machine

A new git worktree has no submodules. Outside a cloud session the same hook runs
`scripts/project-setup.sh --hook`, on macOS or Linux:

- It runs `git submodule update --init` only for a submodule that isn't checked out. One at another
  commit than the pin stays there. (A cloud session moves it back to the pin.)
- With nothing missing it prints nothing. Otherwise it prints one line, and on a failure that line
  names the script to run by hand, which shows git's output and exits with its code. The hook itself
  always exits 0.
- A worktree downloads its own copy of JUCE and hidapi, so its first session start takes a while.
- It installs no tools: CMake and a compiler are yours ([BUILDING](BUILDING.md)).

## Running the checks

These are the CI jobs' own commands (`build.yml`), and all of them run in a cloud session:

```bash
clang-format --dry-run --Werror Source/*.cpp Source/*.h Tests/*.cpp Tests/*.h
shellcheck -x scripts/*.sh Tests/scripts/*.sh Tests/scripts/stubs/fake
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DFLOWTOYS_WARNINGS_AS_ERRORS=ON \
  -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
cmake --build build --parallel
ctest --test-dir build --output-on-failure
xvfb-run -a build/FlowtoysUpdater_artefacts/Release/FlowtoysUpdater --version
xvfb-run -a build/FlowtoysUpdater_artefacts/Release/FlowtoysUpdater --list
```

Use `-DCMAKE_BUILD_TYPE=Debug` (and `…_artefacts/Debug/`) for CI's Debug leg.

## What a cloud session can't do

- **Flash or see a prop.** There is no USB. `--list` prints `no props found`. Anything touching `hid_*`
  or the flash state machine still ends with the hardware hand-off in [`CLAUDE.md`](../CLAUDE.md).
- **Build for macOS or Windows,** or run the macOS release scripts for real (their tests run, against
  stubs). Those legs only run in CI.
- **Build the binary that ships.** CI builds it in an `ubuntu:22.04` container; the session has the
  Docker client but no running daemon. The session's compiler is Ubuntu 24.04's GCC 13, which no CI leg
  uses (they use GCC 11 and 15), so a green build here does not replace CI's Linux legs.
- **Sign, notarize or release.** There are no secrets, and there should be none.
- **Run the PR checks** (Conventional Commit title, TruffleHog). They run in CI on every PR.
- **Reach the firmware host** unless `updater.flowtoys.com` is in the allowed domains.

## Observed

On 2026-12-25, in a cloud session on Ubuntu 24.04.5 x86-64 (4 cores, 15 GB, root), default Limited
network:

- `scripts/cloud-setup.sh` from nothing: 42 s and 40 s on two runs (apt 4 to 6 s for the 11 packages
  the image lacked, submodules 35 s, both tools under 1 s). A second run: 0.3 s, every step skipped.
  After removing one submodule, two packages and shellcheck by hand, the next run put back only those
  (4 s).
- The image already had cmake 3.28.3, ninja, GCC 13.3.0, uv and an unpinned clang-format; it lacked
  shellcheck, ccache and 10 of the `-dev` packages.
- Ubuntu 24.04's apt shellcheck (0.9.0) fails the lint on `scripts/macos-release.sh` (SC2015, an
  info-level note) where CI passes. shellcheck 0.12.0 from PyPI passes, and reports SC2337, which 0.9.0
  doesn't know. Hence the PyPI build.
- GCC 13 fails the `-Werror` build on one false `-Wdangling-reference` inside JUCE
  (`juce_LookAndFeel_V2.cpp:413`), the only diagnostic in the whole build. `CMakeLists.txt` keeps that
  warning non-fatal on GCC 13 only.
- With that: configure 26 s (fetches Catch2 from GitHub), Release build about 3 min 20 s with a cold
  ccache, Debug configure and build 1 min 46 s, ctest 111 of 111 passed in about 10 s for each, and the
  launch smoke test passed for both (`FlowtoysUpdater 1.4.0`, `no props found`, exit 0). A Release
  rebuild from an empty build folder with a warm ccache: configure 33 s, build 52 s.
- The network proxy refused one host: `updater.flowtoys.com` (HTTP 403 on CONNECT), tried by hand for
  the live catalog. No setup step and no check uses it. Ubuntu's mirrors, PyPI, `github.com` and
  `raw.githubusercontent.com` were all served by the default list.
- `docker ps` fails: no daemon socket.
