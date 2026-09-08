# Zuoya Keyboard Configurator

Desktop application for configuring the **Zuoya GMK104** mechanical
keyboard — RGB lighting, key/layer remapping, macros, the built-in
screen (images/GIF, time), profiles. Written in **C++20 + Qt6/QML**,
macOS-first initially, with an eye toward cross-platform support.

This project was developed for personal use, since there was no program for MacOS.

![start](pics/1.png)
![light](pics/2.png)

## About the project

The Zuoya GMK104 has no official protocol documentation — only a
source-less Windows utility from the manufacturer. So the entire HID
protocol in this project was **reverse-engineered by hand** on real
hardware: brute-forcing command ids, cross-checking against the open
VIA/QMK protocol (the keyboard turned out to be mostly VIA-compatible),
capturing and parsing real USB traffic from the official application
(`gmk104.pcapng`), and in one case — decompiling a third-party OTA tool.

Core project principle: **nothing is considered working until it's
verified experimentally**. Every capability in `PROTOCOL.md` is
tagged with a confidence level — from "round-trip verified on real
hardware" to "just a hypothesis based on id-range coincidence." The UI
does not show features that lack a confirmed protocol (see
`core/Capabilities/DeviceCapabilities.h`) — for example, the
application deliberately has no "Reset to factory settings" button,
because `id_eeprom_reset` was tested and confirmed to do nothing on
this firmware.

Details of the protocol research, including bugs found and fixed along
the way (broken HID interface selection, wrong macro-key code base,
unreliable macro buffer writes) — see `PROTOCOL.md`.

## Features

- **Key remapping** — 4 layout layers, reads/writes the keyboard buffer
  directly (not by matrix coordinates — the device doesn't support that
  mode).
- **RGB lighting (RGB Matrix)** — brightness, effect, speed, color, live
  preview. Per-key lighting is not supported by the protocol (no
  separate channel found).
- **RGB Hotkeys** — assign hardware lighting hotkey codes
  (`RGB_TOG`/`RGB_MOD`/`RGB_SPI`/`RGB_SPD`, etc.) to any key.
- **Macros** — local action editor (tap/down/up/delay,
  drag-and-drop), 16 slots, reliable device writes with
  read-back verification.
- **Screen** — upload images and animations (240x135, RGB565) to both
  memory slots, configure underglow lighting, and sync the device
  clock — via a separate HID channel.
- **Profiles** — local settings snapshots (layout + lighting), created
  from the current device state, import/export as JSON.
- **UI in 6 languages** — ru/fr/es/pt/de/zh.

What is **not** implemented and why — see the "Known limitations"
section below and the full registry in `PROTOCOL.md`.

## Supported platforms

| Platform | Status |
|---|---|
| macOS (Apple Silicon / Intel) | Primary platform — fully working, including the real HID transport (IOKit) |
| Windows 10/11 | The app builds and runs, but the real HID transport is **not implemented** (see below) — only works in mock mode |
| Linux (x86_64) | Same situation as Windows |

`core/` and `ui/` are fully OS-independent, written in portable
C++/Qt — the limitation is confined to `platform/windows` and
`platform/linux`, where each transport method honestly returns
`NotImplemented` instead of unverified code: the project had no access
to real Windows/Linux machines with this device to verify a
`hid.dll`/`SetupAPI` or `hidraw`/`udev` implementation as rigorously as
the protocol was verified on macOS. Headers under `platform/windows/`,
`platform/linux/` contain a plan for future implementation.

## Connecting the keyboard

The application talks to the keyboard directly over HID, without
additional drivers — you just need a **USB-C** cable (the device
physically has Bluetooth/2.4G wireless modes, but the switching/
operating protocol over them hasn't been researched — use a wired
connection).

### macOS

1. Connect the keyboard via USB-C.
2. On the first access to HID devices, macOS may prompt for the
   **Input Monitoring** permission:
   - System Settings → Privacy & Security → Input Monitoring.
   - Enable the toggle for the terminal (if launching from one) and
     for `zuoya-configurator`/`zuoya-diagnostics`.
   - If the app isn't in the list yet — run
     `zuoya-diagnostics list` once (macOS usually adds an entry
     automatically on the first access attempt), then enable the
     permission and run it again.
3. Check that the device is visible to the system:
   ```bash
   ./build/diagnostics/zuoya-diagnostics list --filter zuoya
   ```
   The keyboard is identified by `VID=0x320F`, `PID=0x5055`,
   manufacturer string `RDR`, product string `ZUOYA GMK104`. The
   device exposes 4 HID interfaces simultaneously — that's normal, the
   app itself picks the right (command) interface by
   `usagePage`/`usage`.
4. Launch `zuoya-configurator` — on a normal connection the status in
   the sidebar should switch to "Connected" automatically.

**If the device isn't found**: most often this is a missing Input
Monitoring permission — the symptom looks exactly like that (`list`
doesn't show the device, `watch`/`send` in diagnostics fail with
`OpenFailed`/`PermissionDenied`).

### Windows / Linux

The real HID connection isn't implemented yet (see the platform table
above). The app can be built and run with `ZUOYA_USE_MOCK_DEVICE=ON`
to test the interface against a simulated device — connecting to a
real keyboard won't work yet.

## Building and running

Full instructions for all three platforms, the list of CMake options,
and troubleshooting common problems — in [`BUILDING.md`](BUILDING.md).
Quick start for macOS:

```bash
# Dependencies
xcode-select --install
brew install cmake qt@6
export CMAKE_PREFIX_PATH="$(brew --prefix qt@6)"

# Build + tests
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure

# Run the GUI application
./build/app/zuoya-configurator.app/Contents/MacOS/zuoya-configurator

# Diagnostic CLI — low-level HID polling with no protocol assumptions
./build/diagnostics/zuoya-diagnostics list
./build/diagnostics/zuoya-diagnostics list --filter zuoya
```

Verify the build without a real device (mock transport):

```bash
cmake -S . -B build-mock -DCMAKE_BUILD_TYPE=Debug -DZUOYA_USE_MOCK_DEVICE=ON
cmake --build build-mock -j
```

## Testing

96 unit tests (GoogleTest), green under a normal build, as well as
under AddressSanitizer+UBSan and ThreadSanitizer. More details,
including running a specific suite and the sanitizer runs — in
[`TESTING.md`](TESTING.md).

```bash
ctest --test-dir build --output-on-failure
./build/tests/zuoya_core_tests --gtest_filter=CommandQueueTest.*
```

## Known limitations

- **Reset to factory settings** — the command was tested on real
  hardware; the firmware doesn't implement it. The app has no such
  button.
- **Real HID transport on Windows/Linux** — not implemented (see
  above), no access to hardware to verify it.
- **Per-key RGB lighting** — no protocol channel found.
- **Win/Mac modifier layout switching and wireless mode switching** —
  physically present on the device, command not identified.
- **Battery level** — command not found.
- **Uploading images to the screen** — the format is confirmed from
  real traffic of the official application on this same device, but
  this project's own round-trip write test (not just reading) hasn't
  been done yet.
- **Saving settings to non-volatile memory on power-off without
  reconnecting** (`id_custom_save`) — the command was deliberately
  never invoked (risk for an undocumented command); all confirmed
  writes were verified only via reconnection (disconnect/connect), not
  via a full power cycle.

The full registry of confirmed/unconfirmed protocol commands, with the
methodology and confidence level for each item — in `PROTOCOL.md`.

## Releases

Installers for macOS (`.dmg`), Windows (`.exe`, Inno Setup), and Linux
(`.AppImage`) are built automatically in GitLab CI on a git tag of the
form `v1.0.0` — see [`.gitlab-ci.yml`](.gitlab-ci.yml). None of the
three installers is signed or notarized (no developer certificate) —
on first launch Gatekeeper/SmartScreen will show a warning; how to get
past it — in [`installer/README.md`](installer/README.md).

## Documentation

- [`ARCHITECTURE.md`](ARCHITECTURE.md) — module layout, layers,
  threading model.
- [`PROTOCOL.md`](PROTOCOL.md) — the device's HID protocol: what's
  confirmed, what isn't, and exactly how it was verified.
- [`BUILDING.md`](BUILDING.md) — detailed build instructions for
  macOS/Windows/Linux, CMake options, common problems.
- [`TESTING.md`](TESTING.md) — running tests, mock mode, protocol
  fixtures, sanitizer runs.
- [`installer/README.md`](installer/README.md) — about building
  installers and the lack of signing/notarization.
