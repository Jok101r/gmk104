# Architecture

> This document is updated as phases progress. Current as of
> **Phase 5 — UI Foundation**.

## The ui/ layer (Phase 5)

```text
ui/
  models/       — KeyboardLayout (plain data, C++, no Qt): the
                  physical layout of the Zuoya GMK104 with real buffer
                  offsets (see PROTOCOL.md). KeyboardLayoutModel — a
                  thin QAbstractListModel wrapper for QML.
  viewmodels/   — DeviceViewModel: the single QML <-> DeviceManager
                  bridge. Marshals DeviceManager callbacks (from a
                  foreign thread) onto the Qt UI thread via
                  QMetaObject::invokeMethod(...,
                  Qt::QueuedConnection). This is the only place in the
                  project where the core layer "meets" Qt's threading
                  model.

resources/qml/  — presentation layer (spec, section 3: QML only for
                  UI). Main.qml, Sidebar.qml, StatusBar.qml,
                  VirtualKeyboard.qml, DashboardPage.qml,
                  PlaceholderPage.qml, Theme.qml — all files live in
                  one QML resource directory, so they see each other
                  as types without an explicit import.
```

**Important Phase 5 lesson:** before this phase the project had never
gone through a real `cmake --build` with actual Qt6 — every earlier
check was a targeted compile of individual `.cpp` files via `clang++`.
The first full build immediately uncovered real bugs that the targeted
checks had missed: incorrect use of `qt_add_resources` (you just need
to add the `.qrc` to the target's source list), missing
`CMAKE_AUTORCC`, and — non-obviously — a QML context property name
colliding with a child component's local property name of the same
name (`deviceViewModel: deviceViewModel`) silently resolved to
`undefined` instead of the expected value. All three are fixed; the
project now genuinely builds and runs (verified live, not just by
compiling) on macOS.

## Layers (as of Phase 4)

```text
app/          — the Qt application (QGuiApplication + QML engine).
                Contains no HID/protocol logic. For now: only a
                placeholder QML window (the real Dashboard — Phase 5).

core/         — platform-independent business logic.
  Error/       — Result<T>/ErrorCode: a single error model without
                 exceptions on hot I/O paths.
  Logging/     — Logger + ILogSink (console/file). Injectable, not a
                 global singleton (though a statically-accessible
                 instance() is provided for convenience).
  Transport/   — IKeyboardTransport (contract), MockKeyboardTransport,
                 DeviceInfo, DeviceFilter (VID/PID AND/OR
                 usagePage/usage AND/OR name substring — usagePage/usage
                 were added in Phase 4, required to pick the right one
                 out of several HID interfaces on the same device).
  DeviceDiscovery/ — IDeviceDiscovery (contract), MockDeviceDiscovery.
  Protocol/    — KeyboardProtocol: encode/decode for confirmed Zuoya
                 GMK104 commands (see PROTOCOL.md). The only place in
                 the codebase that "knows" the concrete protocol
                 bytes.
  Queue/       — CommandQueue: the single write point into the
                 transport, a dedicated worker thread, timeout+retry,
                 priorities, cancellation (spec, section 10).
  DeviceManager/ — DeviceManager: connection state (spec, section 9),
                 owns the transport and CommandQueue, orchestrates
                 discovery -> connect -> sync -> ready.
  Capabilities/ — DeviceCapabilities (spec, section 12) + confirmed
                 values for the real device.

platform/     — platform implementations of IKeyboardTransport/IDeviceDiscovery.
  macos/       — MacDeviceDiscovery + MacKeyboardTransport (IOKit HID
                 Manager). The first real (non-mock) implementation —
                 Phase 2.
  windows/     — WindowsDeviceDiscovery/WindowsKeyboardTransport
                 (Phase 12): a compilable scaffolding implementation,
                 every method honestly returns
                 ErrorCode::NotImplemented — the real hid.dll/
                 SetupAPI code isn't written, because there's no
                 access to a real Windows machine to verify it (same
                 principle as for the protocol — don't pretend
                 something is verified). The headers contain a
                 detailed plan of the Win32 HID API calls needed.
  linux/       — LinuxDeviceDiscovery/LinuxKeyboardTransport
                 (Phase 12): the same scaffolding strategy as Windows
                 above, implementation plan via hidraw/udev (or
                 libhidapi).

diagnostics/  — a console CLI utility (see spec, section 5): list/watch/send/
                feature-get/feature-set on top of the raw
                IKeyboardTransport, with no assumptions about the
                Zuoya protocol.

tests/        — GoogleTest unit tests for the portable parts of core/
                (DeviceFilter, MockDeviceDiscovery, MockKeyboardTransport,
                Logger, Result, KeyboardProtocol, CommandQueue,
                DeviceManager). MacDeviceDiscovery/MacKeyboardTransport
                are tested only manually on a real macOS machine +
                device (IOKit isn't available outside macOS, see
                TESTING.md).
```

## Command flow (Phase 4)

```text
DeviceManager::getLayerCount(callback)
        │  (calling thread — not blocked)
        ▼
KeyboardProtocol::encodeGetLayerCount()      — pure function, bytes
        │
        ▼
CommandQueue::enqueue(DeviceCommand)         — thread-safe
        │  (CommandQueue worker thread)
        ▼
IKeyboardTransport::write()/read() with retry   — timeout=800ms, 2 retries
        │
        ▼
KeyboardProtocol::decodeLayerCount()         — recognizes the error envelope
        │
        ▼
callback(Result<uint8_t>)                    — on the CommandQueue worker thread
```

This is a direct implementation of the scheme from the spec (section
10): `UI -> Service -> CommandQueue -> ProtocolEncoder -> Transport ->
Keyboard`, where encoding happens BEFORE enqueueing, and decoding
happens outside, when the result comes back. `CommandQueue` itself
knows nothing about the meaning of the bytes.

## Keyboard VID/PID/usagePage/usage — now confirmed (as of Phase 3)

Update after Phase 3: the real VID=`0x320F`/PID=`0x5055` and the
working command interface (`usagePage=0xFF60, usage=0x61`) are
confirmed experimentally (see PROTOCOL.md).
`DeviceManager::confirmedZuoyaGmk104Filter()` is the only place in the
code where these values are hardcoded, with a reference to the source
(PROTOCOL.md). `DeviceFilter` still also supports a case-insensitive
substring match on manufacturer/product — this remains useful for
`diagnostics list --filter ...`, when identifying a device manually
(e.g. on a new firmware/hardware revision, before re-confirming
VID/PID).

## Principles established since Phase 1

1. **`core/` knows nothing about the specific OS and nothing about
   Qt.** `app/` depends on `core/`, never the other way around. This
   guarantees that a Windows/Linux port won't require rewriting the
   business logic.
2. **`core/` encodes NOTHING that hasn't been experimentally
   confirmed.** As of Phase 4 `core/Protocol/KeyboardProtocol`
   contains real, confirmed bytes — but does NOT contain commands
   that lack direct round-trip confirmation in PROTOCOL.md (for
   example, there's no `id_eeprom_reset`/`id_bootloader_jump`).
   `MockKeyboardTransport` still contains no assumptions about the
   format — it's a plain transport, encoding lives above it.
3. **Errors are not exceptions.** `Result<T>` is used everywhere an
   error is expected (device disconnected, timeout, an error envelope
   from the firmware). `CommandQueue` (Phase 4) explicitly
   distinguishes "timeout — retry" from "transport failure — don't
   retry" based on `ErrorCode`, and never throws exceptions under any
   circumstances.
4. **The logger is injected, not a hidden global dependency** of the
   business logic — `core/` components will eventually accept a
   `std::shared_ptr<Logger>` through the constructor rather than
   reaching for `Logger::instance()` directly (that exists for
   convenience in the early stages and point-tools like the
   diagnostics CLI).

## Threading model (Phase 4)

Three threads involved in `core/` as of Phase 4 (the UI thread doesn't
participate yet — the UI arrives in Phase 5):

```text
Calling thread (tests / future UI thread)
    │  connect()/disconnect()/getX() — NEVER block
    ▼
DeviceManager::connectThread_        — one thread per connect() attempt:
    │                                  discovery -> open -> sync, then
    │                                  finishes (join()'d by the next
    │                                  connect() or in the destructor)
    ▼
CommandQueue worker thread             — lives as long as the device
    │                                  stays connected; processes
    │                                  DeviceCommand sequentially
    │                                  (write->read with retry), invokes
    │                                  the callback on ITSELF (not on
    │                                  the calling thread)
    ▼
IKeyboardTransport (Mac: its own thread for CFRunLoop/IOHIDDevice callbacks)
```

Important: `DeviceManager`/`CommandQueue` invoke callbacks on THEIR
OWN threads. Once the Qt UI arrives (Phase 5), marshaling onto the UI
thread is the responsibility of the ViewModel layer
(`ui/viewmodels/`), not `core/` — e.g. via
`QMetaObject::invokeMethod(..., Qt::QueuedConnection)`. This preserves
the principle that "`core/` knows nothing about Qt."

## Platform abstraction (updated in Phase 2/12)

The `app -> platform -> core` dependency diagram and the concrete
mechanisms (IOKit HID Manager on macOS, Windows HID API/SetupAPI,
hidraw/libhidapi/udev on Linux) will be described here as the
corresponding phases are implemented.
