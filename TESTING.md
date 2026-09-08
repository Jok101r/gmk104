# Testing

## Status as of Phase 11 (Stabilization)

96 unit tests (GoogleTest, pulled via `FetchContent`), all green under
a normal build and under a run with AddressSanitizer+UndefinedBehaviorSanitizer
and under ThreadSanitizer (see "Sanitizer runs" below).

- `core::Result<T>` / `core::Result<void>` — correctness of value/error
  storage, `valueOr`, `Error::toLogString()` formatting.
- `core::Logger` — level filtering, fan-out to multiple sinks,
  correctness of `LogEntry` fields.
- `core::toHexString` — the hex-dump format used by the diagnostic mode
  for logs like `[TX] 01 02 10 00 ...`.
- `core::MockKeyboardTransport` — open/close, inbound/feature report
  queues, write observer, connection-drop simulation, behavior on
  repeated/failed `open()`.
- `core::DeviceFilter` — filtering by VID/PID, by name substring
  (case-insensitive), combining criteria via AND.
- `core::MockDeviceDiscovery` — configurable device list, configurable
  error, error reset.
- `core::protocol::KeyboardProtocol` — the shape of all encode*
  functions, decode()/error-envelope distinction, typed decode helpers
  for all confirmed commands, including malformed-packet edge cases
  (empty response, echo mismatch, an error envelope on every typed
  decode helper, not just on the generic `decode()`).
- `core::CommandQueue` — a successful command, timeout+retry,
  priorities, cancel/cancelAll/stop, plus (Phase 11) a high-volume run
  of 300 commands in a row and safe destruction of the queue with
  active/pending commands (long-running / graceful-shutdown scenarios,
  spec section 37).
- `core::DeviceManager` — the full connection-state lifecycle, reading/
  writing the layout (chunked and whole), RGB Matrix round-trip, the
  macro buffer, plus (Phase 11) 10 consecutive connect/disconnect
  cycles — checking for cumulative leaks/stuck state across repeated
  reconnections.
- `ui::Profile` (JSON serialization of profiles, Phase 10/11) —
  toJson/fromJson round-trip, plus rejection of corrupted/fabricated
  files: wrong schema version, wrong layer count, a layer of the wrong
  length after base64 decoding, an empty JSON object. This is the only
  part of the app that reads arbitrary files off disk (profile
  import), so its resilience to garbage input isn't optional.

### What is NOT covered by automated tests (and why)

- `MacDeviceDiscovery`/`MacKeyboardTransport` (IOKit) and all of
  `ui/viewmodels/` (Qt `QObject` classes with signals/slots) have no
  unit tests — the former require a real HID stack and a physical
  device, the latter require a full Qt event loop (`QGuiApplication`)
  for correct signal semantics. Instead of unit tests, these layers
  are verified through a real build + live app run at each phase (see
  the history in README.md) — this process has caught real bugs (QML
  resource wiring, context property naming) that mock-based unit tests
  wouldn't have caught. `ui::Profile` is the exception: it's a plain
  data structure with no `QObject`, so it's covered by separate unit
  tests (see above).
- A real HID round-trip with the physical device is not automated
  (and shouldn't be — CI has no access to the keyboard); all protocol
  facts in `PROTOCOL.md` were obtained manually and are captured as
  deterministic mocks in the tests (`makeRespondingTransportFactory()`
  and similar).

## Sanitizer runs (Phase 11)

The normal build (`ZUOYA_BUILD_TESTS=ON`) doesn't enable sanitizers.
To reproduce the runs used during stabilization:

```bash
# ASan + UBSan (catches buffer overflow, use-after-free, UB) —
# the option is already declared in CMakeLists.txt
cmake -S . -B build-asan -DZUOYA_ENABLE_ASAN=ON -DZUOYA_ENABLE_DIAGNOSTICS=OFF
cmake --build build-asan --target zuoya_core_tests -j
./build-asan/tests/zuoya_core_tests

# ThreadSanitizer (catches data races in CommandQueue/DeviceManager, which
# make heavy use of a worker thread + callbacks from different threads) —
# a separate compiler flag, not declared as a CMake option, since ASan and TSan
# are incompatible in the same binary
cmake -S . -B build-tsan -DZUOYA_ENABLE_DIAGNOSTICS=OFF \
  -DCMAKE_CXX_FLAGS="-fsanitize=thread -fno-omit-frame-pointer" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread"
cmake --build build-tsan --target zuoya_core_tests -j
./build-tsan/tests/zuoya_core_tests
```

**Result as of Phase 11**: 96/96 tests pass under both runs, 0
ASan/UBSan/TSan warnings. AddressSanitizer's `detect_leaks` isn't
supported on macOS (LeakSanitizer is unavailable on this platform) —
to check for leaks the system `leaks <pid>` was used instead on a live
running app (not just on the tests, since `leaks` requires a full
process): 346 reports, but every single one is in
`IOHIDLib`/`GameController.framework` stacks (`GPProcessMonitor` and
similar), i.e. known noise from system HID/GameController singletons
that `leaks` attributes to any process touching the HID API, not leaks
in the `zuoya_core`/`ui` code (no backtrace passes through the app's
own symbols).

## Running

```bash
cmake -S . -B build -DZUOYA_BUILD_TESTS=ON
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Running a specific test:

```bash
./build/tests/zuoya_core_tests --gtest_filter=CommandQueueTest.*
```

## Mock mode

`MockKeyboardTransport` is the only `IKeyboardTransport` implementation
not tied to real HID. Its behavior is fully controlled by the test via
`queueInboundReport()`, `queueFeatureReport()`, `setWriteObserver()`,
`simulateDisconnect()`, `setFailNextOpen()`. `DeviceManagerTest.cpp`
builds a deterministic mock of the full Zuoya GMK104 protocol on top
of it (`makeRespondingTransportFactory()`), reproducing only the
confirmed (PROTOCOL.md) byte patterns.

## Protocol fixtures

A real captured key-layout buffer (1008 bytes from the device) is
saved at `tests/fixtures/dynamic_keymap_buffer_full.bin` — see
`tests/fixtures/README.md`.
