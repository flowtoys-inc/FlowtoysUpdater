# USB HID bootloader protocol

How the app flashes a prop. Everything here is implemented in `Source/PropSession.{h,cpp}` (commands, responses, the flash sequence), `Source/HidTransport.h` (report ID, hidapi reads and writes) and `Source/PropManager.cpp` (discovery); `Tests/FakeBootloader.h` simulates the device side for the unit tests; nothing in this protocol may change without coordinating with the firmware/bootloader on the props (backward compatibility is a hard requirement).

## Device identification

| | |
|---|---|
| USB Vendor ID | `0xF107` (all flowtoys props) |
| Product ID `0x1000` | Capsule 2.0 |
| Product ID `0x1001` | Vision / Club |

Every prop exposes two USB personalities: **app mode** (normal operation) and **bootloader mode** — distinguished by the USB *product string*, which contains `"bootloader"` in bootloader mode. The updater only ever talks to bootloaders:

- A **Vision/Club** found in app mode is sent `AppReset(Bootloader)` to reboot it into the bootloader automatically.
- A **Capsule** must be put into bootloader mode by hand (button sequence; the app links to instructions).
  Its bootloader leaves after 2 s in either of these cases (read from the bootloader source):
  - **USB isn't set up.** The computer hasn't configured the device within 2 s of the bootloader starting, or
    USB has been suspended for 2 s since. This applies however the bootloader was entered, including the
    button sequence.
  - **No HID command arrives.** This applies only to a Capsule plugged in while switched off.

  The app sends `GetVersion(Bootloader)`
  and `GetVersion(App)` from the `Prop` constructor (`PropSession::identify`), right after `hid_open`, on the first 10 Hz poll that
  sees the device, which meets the second condition.

  **macOS can cause the first.** Mac laptops may ask *Allow accessory to connect?* for a new USB device, and
  don't show it to any app until it is allowed. A Capsule leaves its bootloader before most people can click.
  Seen with a Capsule 2.0 rev E on a MacBook (2026-12-12): the prompt vanished and the Capsule dropped off
  USB; on the next try, once macOS let it connect, it stayed in its bootloader. The README has the steps for users.

Discovery is a 10 Hz `hid_enumerate` poll; devices are tracked by USB serial number.

## Framing

All transfers are 64-byte HID output/input reports (`PACKET_SIZE = 64`). On write, a `0x00` report-ID byte is prepended (65 bytes handed to `hid_write`); unused bytes are zero-padded. All integers are **little-endian**.

## Commands (host → device)

| Command | Code | Payload after the u32 command word |
|---|---|---|
| `GetStatus` | `0x00` | — |
| `Update` | `0x01` | `u32 totalBytesToSend`, `u32 crc` (currently always 0), `u16 vid`, `u16 pid`, `u16 hw_rev` |
| `Reset` | `0x02` | — |
| `GetVersion` | `0x10` | `u32 subject` (1 = Bootloader, 2 = App) |
| `Data` | `0x80` | up to 60 bytes of firmware (`DATA_PACKET_MAX_LENGTH = PACKET_SIZE − 4`) |
| `AppReset` | `0xFF` | `u32 subject` — app→bootloader when sent to the app; bootloader→app to boot the new firmware after flashing |

## Responses (device → host)

Responses are read with `hid_read_timeout` (1 s) of 64 bytes, strictly lock-step (one response per request, no correlation IDs). Since nothing ties a reply to its request, a reply that arrives after its read timed out stays queued in hidapi and would be taken as the *next* request's reply. So before every `GetStatus`, and before the read-back's `GetVersion(App)`, the host drains whatever is already queued with non-blocking reads (`hid_read_timeout(…, 0)` until it returns nothing, at most 16 reports; `PropSession::discardPendingInput`).

**`GetStatus` response**: `u8 cmd`, 3 pad bytes, `u32 ackStatus`, `u8 status`, C-string message.
`ackStatus` doubles as the **byte offset the device has acknowledged** — it drives both erase progress and the write cursor during programming.

Status values: `NotSet 0`, `Idle 2`, `EraseBusy 3`, `ProgramIdle 4`, `ProgramBusy 5`, `ProgramDone 6`, `Error 10`.

**`GetVersion` response**: `u8 cmd`, `u8 active`, 2 pad, `u16 vid`, `u16 pid`, `u16 hw_rev`, `u16 fw_rev`, `u32 fw_date`, `char git_rev[8]`, `char fw_ident[20]`. The bootloader subject supplies vid/pid/hw_rev/git_rev; the app subject supplies fw_rev/fw_date/fw_ident. `fw_rev` encodes the version as `(major << 8) | minor`.

## Hardware revisions

`hw_rev` values map to revision letters: `0x300`=C, `0x400`=D, `0x500`=E, `0x600`=F, `0x700`=G, `0x800`=H. Firmware/hardware compatibility is an exact match, with one exception: **Capsule revisions C and D accept each other's firmware**. The connect screen and `--flash` refuse to flash props together if they need different firmware: for Vision/Club any differing revisions, for Capsule any mix other than C with D (so D with E is refused). The bootloader does not stop wrong firmware itself: its `Update` check compares against the `hw_rev` the updater read from it, so the updater is the only guard.

## Flash sequence (per prop, one thread each)

1. `GetStatus`; if not `Idle`, send `Reset` and poll every 10 ms until `Idle`; aborts with a flash error if the device reports `Error`.
2. `Update(totalBytesToSend, crc=0, vid, pid, hw_rev)`.
3. **Erase phase**: poll `GetStatus` — `EraseBusy` → keep waiting; `Error` → abort; `ProgramIdle` → continue. Progress is estimated as `ackStatus / sizeToErase` with hardcoded erase sizes: **51200** bytes (Capsule), **113664** bytes (Vision/Club).
4. **Program phase**: while status is `ProgramIdle` and `ackStatus < totalBytesToSend`, send a `Data` packet containing the 60 bytes at offset `ackStatus` — i.e. the device's acknowledged offset *is* the write cursor, giving implicit retry/resume within a session. A `Data` packet is only sent right after an *answered* `GetStatus`: after a missed reply the device may already have taken the last packet, and since `Data` carries no offset, bytes built from the stale ack would be written further on, undetected by the read-back (issue #68). The drain before each `GetStatus` (see *Responses*) keeps a late reply from shifting every later ack one request behind, which would corrupt the rest of the image the same way. `ProgramDone` → finished. Once every byte is acknowledged (`ackStatus ≥ totalBytesToSend`), the host polls for `ProgramDone` every 100 ms and fails the flash after 20 such answered polls without it (about 2 s), rather than polling forever.
5. **Read-back**: drop any stale queued input reports, then send `GetVersion(App)`. In the bootloader this reads the version block from the app area of flash, so it reports the image just written. It is classified by `FlashOutcome::classifyReadBack` (`Source/FlashOutcome.h`):
   - `fw_rev` equals the image's meta `fw_rev` → **verified**.
   - a different `fw_rev` → **failed**: `FLASH_ERROR`, and no `AppReset`, so the prop stays in its bootloader to be flashed again.
   - no answer, or an image whose meta has no `fw_rev` → **written, unverified**. Counted as a success (never a failure or a re-flash prompt); the end screen says "firmware written" and asks the user to replug the prop.
6. `AppReset(App)` to boot the new firmware (verified and unverified outcomes only).

The firmware image is padded to a multiple of 60 bytes so every `Data` packet is full. There is no CRC (the `crc` field exists in the protocol but the app sends 0, see issue #12); the version read-back above is the only post-flash check, and it confirms the version block, not every byte.

### After `AppReset(App)`

The app does not wait for a prop to come back after the reset; success is decided by the read-back above.

- **Vision/Club** re-enumerates in app mode a fraction of a second later.
- **Capsule 2.0** never comes back on USB: its app firmware does not enable USB, and the bootloader's reset boots straight into the app. That is expected, not a failure. Because the read-back is the only confirmation a Capsule ever gives, the end screen tells the user to unplug and replug a Capsule to finish.

These Capsule behaviors come from reading the firmware sources and from a field report of Capsules not reappearing after a successful flash; the read-back on a Capsule bootloader 1.0 still needs a bench check.

## Failure behavior

- 20 consecutive empty reads (≈20 s of silence at the 1 s timeout) → the prop is marked errored and the UI asks the user to unplug/replug and retry.
- A missed `GetStatus` reply never sends `Data`: the next poll has to be answered first.
- Every byte acknowledged but no `ProgramDone` after 20 answered polls → flash error, no read-back and no `AppReset`, so the prop stays in its bootloader to be flashed again.
- Not yet handled: a reply that arrives later than its 1 s timeout *and* after the next drain is still read one request behind. Drains make that window small, but they can't close it, because the protocol has no correlation IDs.
- A prop that disappears mid-flash simply stops responding (enumeration is paused during flashing); it stays in bootloader mode and can be re-flashed — the bootloader itself is not overwritten.
