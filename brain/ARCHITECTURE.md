# Architecture

FlowtoysUpdater is a small JUCE GUI app (~3.7k lines of application code). It is a linear five-step wizard driven by three global singletons.

## The wizard

`MainComponent` owns a `ScreenManager`, which owns the five screens and advances linearly (`Screen.h` / `ScreenManager.cpp`):

| # | Screen | What happens |
|---|---|---|
| 1 | `PropChooserScreen` | Pick prop type: Capsule 2.0 (PID `0x1000`) or Vision/Club (PID `0x1001`) |
| 2 | `PropConnectScreen` | Wait for props on USB; shows per-type connect instructions (`ConnectPageText.h`, drawn with links by `LinkText`). "Next" needs ≥1 prop, and props that can be updated together (below), else a red boxed warning (`RevisionWarning.h`, the web updater's `#ff5c5c`) |
| 3 | `FirmwareChooserScreen` | Pick a downloaded firmware (filtered by hardware compatibility) or a local `.fwimg` file. The latest for the prop is preselected (below) |
| 4 | `UploadScreen` | Flash all connected props in parallel; progress bar. "Previous" is hidden until every prop is done, updated or failed |
| 5 | `EndScreen` | Done; restart or flash more props of the same type |

Each screen's real work is triggered from its `reset()` (called on entry). In Debug builds, Cmd+N skips to the next screen for UI testing without hardware.

Props flashed together all get one firmware, so the connect screen refuses (red "different hardware
revisions" warning, "next step" disabled) any mix that needs different firmware, for both prop types:
Capsule C and D share firmware and may mix, any other difference is refused, and Vision has no shared
revisions at all. The firmware chooser then offers only firmware every connected prop takes, and its local-file
"Are you SURE?" warning checks every prop, not just the first. The rule is `FirmwareImage::sameFirmwareFamily`
and `isHardwareRevCompatibleWithAll`, built on `isHardwareRevCompatible`, the one place the C+D group is defined.

Visions must also be one type (club, spin17, ...), which a prop reports in `fw_ident`. Older Vision firmware
doesn't name its type, and a prop without firmware can't, so such a Vision is updated alone.
`PropManager::propsIssue` gives the reason for either refusal; the chooser checks it too, for a prop plugged in later.

What the chooser preselects is `FirmwareDefault::indexOf` (`Source/FirmwareDefault.h`):

- **Normally** the latest firmware of the prop's own type. All Vision types share a version, so "latest"
  alone would pick whichever file sorts first. The other types stay in the list, to change a prop's type on
  purpose or to correct a wrong one.
- **A Vision that doesn't name its type:** nothing, and "upload" stays off until the user picks. The prop
  reports whatever type it is given, so a wrong pick sticks.
- **An earlier pick** counts only for the props that were connected when it was made, so a newly connected
  prop starts on the latest again. "Upload same firmware to more props" keeps the pick for any prop.
- **A local file** stays the default for every prop until another firmware is picked.

## Headless mode

Given any `--` option, `Main.cpp` runs the command line instead of the wizard: no window, no
singletons, and the process exits with the command's code. `Source/Cli.{h,cpp}` parses the arguments and runs
`--list` / `--flash` on already-opened `PropTransport`s, so it depends on `juce_core` only and is unit-tested
against `Tests/FakeBootloader.h` (`Tests/CliTests.cpp`). `Source/CliHid.cpp` finds and opens the real props
over hidapi and prints to stdout. On Windows the app is a GUI-subsystem exe; `Source/WinConsole.cpp`
attaches it to the calling console when stdout isn't already redirected.

`Source/CliFirmware.{h,cpp}` finds the firmware: `--list-firmware` prints the server's catalog, and `--flash`
takes a local file or a catalog name. For a name it downloads only that file, checks it against the catalog's
size and sha256, and saves it in `FirmwareManager`'s cache folder. These are the only commands that use the
network. `CliHid.cpp` passes the HTTPS request in as a function, so `Tests/CliFirmwareTests.cpp` runs against
an in-memory server. The user's side is in [COMMAND-LINE.md](COMMAND-LINE.md).

`--flash` keeps the wizard's safety rules: only props of the image's `usb_pid`, props that need different
firmware are refused together even with `--force` (Capsule C+D may mix, as on the connect screen; Visions must be one known type), a revision mismatch is refused unless `--force` (the wizard's "Are you SURE?" override),
and Capsule revisions C and D accept each other's firmware. It flashes all matching props in parallel, one
thread each, like the wizard.

## The singletons

- **`PropManager`** — device discovery and flashing. Polls `hid_enumerate(0xF107, <selected type's PID>)` at 10 Hz on a message-thread timer. Only talks to props whose USB product string contains "bootloader"; a Vision/Club found in app mode is automatically sent an `AppReset` command to reboot into its bootloader (Capsules must be reset by hand — the connect screen shows how). Each connected prop is a `Prop`, a `juce::Thread` that runs one `PropSession` — so a hub of props flashes in parallel. `PropSession` holds the bootloader protocol and the flash state machine and talks to the prop only through `PropTransport` (`write` a 64-byte report, `read` with a timeout); `HidTransport` implements that over hidapi, and the unit tests implement it with a simulated bootloader (`Tests/FakeBootloader.h`). See [HID-PROTOCOL.md](HID-PROTOCOL.md).
- **`FirmwareManager`** — firmware acquisition and parsing. A background thread fetches the catalog at `https://updater.flowtoys.com/firmware/index.json` (parsed in `Source/FirmwareCatalog.h`) and mirrors all `.fwimg` files, checking each one's size and sha256, into `userApplicationDataDirectory/FlowtoysFirmwares`, re-checking hourly. Parsing lives in `Source/FirmwareImage.h`. See [FIRMWARE-FORMAT.md](FIRMWARE-FORMAT.md).
- **`AppUpdater`** — self-update. Checks `https://updater.flowtoys.com/fusion/update.json` at startup (URLs in `Source/UpdateManifest.h`); on a newer version, offers to download and replace/reinstall the app, after checking the download's size and sha256 against `update.json`. See [SELF-UPDATE.md](SELF-UPDATE.md) for the contract.

Pure logic shared by these (version comparison, download filenames, `.fwimg` parsing, hardware-revision rules, the post-flash read-back verdict, the flash state machine, when a flash of several props has ended) is extracted into `Source/VersionUtils.h`, `Source/FirmwareImage.h`, `Source/FlashOutcome.h`, `Source/FlashProgress.h` and `Source/PropSession.{h,cpp}`, which depend only on `juce_core` and are covered by the unit tests in `Tests/`.

## Threads and events

Threads: the JUCE message thread (UI + the 10 Hz device poll), one `FirmwareManager` thread, one `AppUpdater` thread, one thread per `Prop` while flashing, plus JUCE `DownloadTask` and hidapi-internal threads.

Quitting while a request is running: the `FirmwareManager` and `AppUpdater` destructors wait for their thread
with `Network::waitForWorker` (`Source/Network.h`), which ends the process if a stalled request takes over 10 s.
Destroying either one under its running thread corrupts memory. Before 1.4.1, quitting during the first
firmware download crashed that way (seen on Linux, 2026-12-26).

Cross-thread UI notification goes through `QueuedNotifier<T>` (`Source/QueuedNotifier.h`), a FIFO + `AsyncUpdater` event bus: background threads post event objects, listeners receive them on the message thread. Screens subscribe to the managers' notifiers and repaint on events. A full queue drops events, so never rely on one arriving: during a flash the 10 Hz timer also checks whether every prop is done.

Firmware is shared as `std::shared_ptr<Firmware>`, so the hourly refresh can't free a firmware the UI or a flash thread still holds (#9). HID reads time out after 1 s and enumerated handles are closed (#10). The 10 Hz `hid_enumerate` still runs on the message thread.

## Layout

```
CMakeLists.txt          build definition; THE version number lives here
Source/                 app code (screens, managers, Prop protocol, extracted logic headers)
Tests/                  Catch2 unit tests
ThirdParty/JUCE         JUCE framework (pinned submodule)
ThirdParty/hidapi       hidapi (pinned submodule)
Resources/              icons and prop images (compiled in via juce_add_binary_data)
.github/workflows/      CI (build.yml, pr-checks.yml) and release (release-please.yml → release.yml)
install.iss             Windows installer (Inno Setup, built in CI)
launchApp.sh            macOS pkg postinstall (launches the app after install)
brain/                  you are here
```

Historical note: the repo previously used JUCE 5.4.7 via Projucer-generated projects (`Builds/`, `JuceLibraryCode/`, `FlowtoysUpdater.jucer`) with Travis CI, and vendored a 2013 hidapi (`Source/hid.c`, `Source/hid_osx.c`, `External/`). Those were replaced in the 2026 modernization and removed (#7).
