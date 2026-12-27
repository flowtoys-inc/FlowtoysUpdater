# FlowtoysUpdater

Desktop app for updating the firmware on [flowtoys](https://flowtoys.com) props — **Capsule 2.0** and **Vision** (club) — over USB.

Plug in your prop, pick a firmware, press upload. The app finds props on USB, downloads the latest firmware images from flowtoys automatically, and can flash several props at once from a USB hub.

Runs on macOS (Apple Silicon and Intel), Windows (x64), and Linux.

## Download

- Latest builds: [GitHub Releases](https://github.com/flowtoys-inc/FlowtoysUpdater/releases/latest). Take the `.pkg` for macOS or the `.exe` for Windows.
- What changed in each version: [CHANGELOG.md](CHANGELOG.md). It starts at 1.2.1; for older versions see [all releases](https://github.com/flowtoys-inc/FlowtoysUpdater/releases).
- User instructions: [flowtoys product support](https://flowtoys.com/pages/product-support) → flowOS firmware update

The macOS app is signed and notarized. The Windows installer isn't code signed, so SmartScreen may say *Windows protected your PC*: choose *More info → Run anyway*.

### Mac doesn't find your Capsule

Mac laptops can ask *Allow accessory to connect?* when you plug in a prop, and hide it from the updater until you allow it. A Capsule only waits a moment, so the question can disappear before you click.

1. In **System Settings → Privacy & Security → Allow accessories to connect**, choose **Automatically When Unlocked**. Note what it was set to.
2. Keep the Mac unlocked and connect the Capsule again.
3. When you've finished updating, change the setting back. While it's on, the unlocked Mac accepts any accessory without asking.

## Command line

The same app runs without a window when given an option, for support, scripting and CI:

```bash
FlowtoysUpdater --version                 # print the version
FlowtoysUpdater --list                    # list connected props, with hardware and firmware revisions
FlowtoysUpdater --list-firmware           # list the firmware on flowtoys' server
FlowtoysUpdater --flash firmware.fwimg    # flash every connected prop of the image's type
FlowtoysUpdater --flash "flowOS 2.12-capsule-e.fwimg"   # the same, downloading that firmware if needed
```

On macOS the executable is `FlowtoysUpdater.app/Contents/MacOS/FlowtoysUpdater`. `--flash` only flashes props in their bootloader (a Vision in normal mode is rebooted into it, as in the app). It refuses a firmware made for a different hardware revision unless you add `--force`. Exit codes: 0 ok, 1 a flash failed, 2 bad arguments or image, 3 refused, 4 download failed. `--help` lists everything.

`--list-firmware` and downloading by name need 1.4.1 or later. Full steps for macOS, Windows and Linux: [brain/COMMAND-LINE.md](brain/COMMAND-LINE.md).

## Building from source

```bash
git clone --recurse-submodules https://github.com/flowtoys-inc/FlowtoysUpdater.git
cd FlowtoysUpdater
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

The app lands in `build/FlowtoysUpdater_artefacts/Release/`. Full per-platform instructions (dependencies, universal macOS builds, Linux udev rule, tests) are in [brain/BUILDING.md](brain/BUILDING.md).

## Documentation

| Document | Contents |
|---|---|
| [brain/COMMAND-LINE.md](brain/COMMAND-LINE.md) | Updating firmware from the command line, on every platform |
| [brain/BUILDING.md](brain/BUILDING.md) | Build prerequisites and commands per platform, running the tests |
| [brain/ARCHITECTURE.md](brain/ARCHITECTURE.md) | How the app is put together: screens, managers, threads |
| [brain/HID-PROTOCOL.md](brain/HID-PROTOCOL.md) | The USB HID bootloader protocol used to flash props |
| [brain/FIRMWARE-FORMAT.md](brain/FIRMWARE-FORMAT.md) | The `.fwimg` firmware file format and the server index |
| [brain/SELF-UPDATE.md](brain/SELF-UPDATE.md) | What the in-app updater reads: release file names and `update.json` |

## Contributing

Pull requests are welcome. The flowtoys-inc rules for every repo are in [CONTRIBUTING.md](https://github.com/flowtoys-inc/dev-standards/blob/main/CONTRIBUTING.md), with the full version for AI assistants in [CLAUDE.md](https://github.com/flowtoys-inc/dev-standards/blob/main/CLAUDE.md). In short:

- Branch off `master`, and give the PR a [Conventional Commit](https://www.conventionalcommits.org/) title such as `fix: keep the firmware list after a failed download`. PRs are squash-merged, and the title drives the version and changelog.
- Before pushing, format the code and build with warnings as errors:

  ```bash
  uvx clang-format@23.1.3 -i Source/*.cpp Source/*.h Tests/*.cpp Tests/*.h
  cmake -B build -DCMAKE_BUILD_TYPE=Release -DFLOWTOYS_WARNINGS_AS_ERRORS=ON
  cmake --build build --parallel && ctest --test-dir build --output-on-failure
  ```

- Anything touching USB/HID or flashing needs testing on a real prop. Say in the PR what you flashed.

## Versions and releases

Versions follow [semantic versioning](https://semver.org), and each release is tagged `vX.Y.Z`. [release-please](https://github.com/googleapis/release-please) writes the version, the changelog and the tag from PR titles, so don't edit or create those by hand. flowtoys maintainers test each release on real props and then publish it to the in-app updater, which reads the files described in [brain/SELF-UPDATE.md](brain/SELF-UPDATE.md).

## License

FlowtoysUpdater is licensed under the [GPLv3](LICENSE). It is built on [JUCE](https://juce.com) (used under the AGPLv3, which GPLv3 permits combining with) and [hidapi](https://github.com/libusb/hidapi).

Originally written by [Ben Kuper](https://github.com/benkuper).
