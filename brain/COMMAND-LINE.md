# Updating firmware from the command line

The desktop app updates props without opening its window when it is started with an option. This page
has the full steps for macOS, Windows and Linux. How it works inside is in
[ARCHITECTURE.md](ARCHITECTURE.md#headless-mode).

| Option | What it does | Since |
|---|---|---|
| `--version` | Prints the app version. | 1.3.0 |
| `--list` | Lists the connected props, not firmware. | 1.3.0 |
| `--flash <file.fwimg>` | Updates every connected prop the file is for. | 1.3.0 |
| `--force` | With `--flash`: accepts firmware for another hardware revision. | 1.3.0 |
| `--list-firmware` | Lists the firmware on flowtoys' server. | 1.4.1 |
| `--flash <name>` | The same as `--flash` with a file, but downloads that one firmware first if there is no current saved copy. | 1.4.1 |
| `--help` | Prints the options and exit codes. | 1.3.0 |

## Update a prop

Get the app from [Releases](https://github.com/flowtoys-inc/FlowtoysUpdater/releases/latest) and quit it
if its window is open: the window and the command line can't both talk to a prop.

### 1. Connect the prop

- **Capsule 2.0:** connect it so that it lights up blue. That is its bootloader, the only mode in which it
  can be updated. If it doesn't turn blue, save page 5 mode 10 or
  [reset it](https://flowtoys2.freshdesk.com/support/solutions/articles/6000243506-how-to-reset-capsule-2-0-vision-light-or-vision-club-core)
  while it is plugged in and turned on. If a Mac doesn't find it, see
  [the README](../README.md#mac-doesnt-find-your-capsule).
- **Vision:** just connect it. `--flash` restarts it into its bootloader.

### 2. Run the commands

These use a Capsule with hardware revision E. Change the firmware name to the one you need
([which one?](#choose-the-firmware)), and keep the quotes, because the names contain spaces.

**macOS**, in Terminal:

```bash
/Applications/FlowtoysUpdater.app/Contents/MacOS/FlowtoysUpdater --list
/Applications/FlowtoysUpdater.app/Contents/MacOS/FlowtoysUpdater --list-firmware
/Applications/FlowtoysUpdater.app/Contents/MacOS/FlowtoysUpdater --flash "flowOS 2.12-capsule-e.fwimg"
```

**Windows**, in Command Prompt:

```bat
"C:\Program Files\FlowtoysUpdater\FlowtoysUpdater.exe" --list
"C:\Program Files\FlowtoysUpdater\FlowtoysUpdater.exe" --list-firmware
"C:\Program Files\FlowtoysUpdater\FlowtoysUpdater.exe" --flash "flowOS 2.12-capsule-e.fwimg"
```

The prompt can come back before the text does, because Command Prompt doesn't wait for a windowed app. In
a script, put `start /wait ""` in front so that `%ERRORLEVEL%` is the exit code.

**Linux**, in the folder where you unzipped the release:

```bash
chmod +x FlowtoysUpdater
./FlowtoysUpdater --list
./FlowtoysUpdater --list-firmware
./FlowtoysUpdater --flash "flowOS 2.12-capsule-e.fwimg"
```

Linux needs the [udev rule](BUILDING.md#udev-rule-device-access-without-root) to reach a prop without root,
and libcurl (Debian/Ubuntu: `libcurl4`) to list or download firmware. Without libcurl it still updates props
from local files.

### 3. Finish

A good run counts up to 75%, then says `done (verified)` for each prop. Unplug a Capsule and plug it back in
to start the new firmware. A Vision restarts by itself. Don't unplug a prop during the update. If an update
fails, unplug the prop, plug it back in and run the command again.

## On 1.3.0 and 1.4.0

`--list-firmware` and downloading by name don't exist there, and `--flash` takes only a file. On macOS and
Windows, open the app while online and wait until your file is in [this folder](#saved-firmware). The first
time, the app downloads every firmware file, which can take a few minutes. Then quit it and pass the file:

```bash
/Applications/FlowtoysUpdater.app/Contents/MacOS/FlowtoysUpdater --flash ~/Library/FlowtoysFirmwares/"flowOS 2.12-capsule-e.fwimg"
```

```bat
"C:\Program Files\FlowtoysUpdater\FlowtoysUpdater.exe" --flash "%APPDATA%\FlowtoysFirmwares\flowOS 2.12-capsule-e.fwimg"
```

The Linux builds of 1.3.0 and 1.4.0 can't download firmware at all, in the window either, because they were
built without HTTPS support. List and download it with curl instead (write spaces as `%20`):

```bash
curl -s https://updater.flowtoys.com/firmware/index.json | grep '"file"'
curl -f -o capsule-e.fwimg "https://updater.flowtoys.com/firmware/flowOS%202.12-capsule-e.fwimg"
./FlowtoysUpdater --flash capsule-e.fwimg
```

## Choose the firmware

A name is `flowOS <version>-<model>-<hardware revision>.fwimg`.

- **Capsule 2.0:** `--list` shows the revision. Revisions C and D both use the `capsule-d` file.
- **Vision:** match the model **and** the revision. The updater refuses the wrong revision, but it does
  **not** notice the wrong model, such as spin17 firmware on a club. `--list` shows both, for example
  `hardware rev E (0x500), firmware 2.10 (flowOS/spin17)`, but only for a Vision in its bootloader. To get
  there without updating it, open the app, wait for the Vision to turn blue, and quit the app.
  `flowOS/club` is the long handle club and `flowOS/delphin` the short handle one.

## Which firmware `--flash` uses

1. A file at that path, if there is one. Nothing is downloaded.
2. Otherwise, a name from `--list-firmware` (the `.fwimg` ending is optional). A saved copy is used if its
   size and sha256 match the server's list. If not, only that file is downloaded, checked the same way and
   saved.
3. If the server can't be reached, a saved copy with that name is used, and the output says so.

### Saved firmware

The window and the command line share one folder. The window keeps a copy of every file on the server; the
command line adds only what you ask for.

| Platform | Folder | List it |
|---|---|---|
| macOS | `~/Library/FlowtoysFirmwares` | `ls ~/Library/FlowtoysFirmwares` |
| Windows | `%APPDATA%\FlowtoysFirmwares` | `dir "%APPDATA%\FlowtoysFirmwares"` |
| Linux | `~/.config/FlowtoysFirmwares` | `ls ~/.config/FlowtoysFirmwares` |

## When it refuses

Nothing is written to any prop when the output starts with `refused:`.

- No prop of the firmware's type is in its bootloader.
- The firmware is for another hardware revision. `--force` overrides this. Use it only on a prop you can
  recover.
- The connected props need different firmware. `--force` doesn't override this: connect fewer props. 1.3.0
  and 1.4.0 check this only for Vision, so there, connect one Capsule revision at a time.
- Visions of different types are connected, or several and one doesn't say which type it is (its firmware is
  old or missing). `--force` doesn't override this either: update one kind at a time. 1.4.1 and older don't
  check this.

| Exit code | Meaning |
|---|---|
| 0 | OK |
| 1 | At least one prop failed to update |
| 2 | Bad arguments, not a firmware file, or no firmware with that name |
| 3 | Refused, nothing was updated |
| 4 | The firmware list or file could not be downloaded (since 1.4.1) |

## Checked on real props

- **2026-12-12, macOS, a Capsule 2.0 rev E:** `--list` and `--flash` with a local file worked. The Capsule
  stayed in its bootloader after `--list`, and ran the new firmware after a replug.
- **Not yet checked:** a Vision, a refusal on a real prop, the Windows console, and flashing firmware that
  `--flash` downloaded itself.
