# Building the project

This document describes building the **Zuoya Keyboard Configurator** on
all three target platforms (spec, section 2). Status as of
**Phase 12**:

| Platform | `core`/`tests` (platform-independent logic) | `platform/` (real HID transport) | `app`/`diagnostics` |
|---|---|---|---|
| macOS (Apple Silicon/Intel) | ✅ Builds and tests pass | ✅ Implemented (IOKit HID Manager, Phase 2) | ✅ Builds |
| Windows 10/11 | Expected to build (Qt6+MSVC — the architecture is platform-independent), not verified on real hardware | 🚧 Scaffolding (Phase 12): compiles, `IKeyboardTransport`/`IDeviceDiscovery` return `NotImplemented` — the real hid.dll/SetupAPI code isn't written or verified on real Windows hardware | `app` should build and run in mock mode; `diagnostics` doesn't build — see below |
| Linux (x86_64) | Expected to build (same reason) | 🚧 Scaffolding (Phase 12): compiles, `IKeyboardTransport`/`IDeviceDiscovery` return `NotImplemented` — the real hidraw/udev code isn't written or verified on real Linux hardware | `app` should build and run in mock mode; `diagnostics` doesn't build — see below |

The key architectural fact this rests on: `core/` has **zero**
dependencies on Qt or on any specific OS (see `ARCHITECTURE.md`).
`platform/windows/` and `platform/linux/` (Phase 12) implement
`IKeyboardTransport`/`IDeviceDiscovery` in fully portable C++ (verified
with `clang++ -fsyntax-only` under the project's full warning set on
the macOS development machine — the files themselves contain no
Windows/Linux-specific headers at all), but each method deliberately
returns `Error{ErrorCode::NotImplemented}` instead of unverified HID
code — the same principle applied to the device protocol
(`PROTOCOL.md`, spec section 48): don't pretend something is verified
when it isn't. The headers (`WindowsKeyboardTransport.h`,
`LinuxKeyboardTransport.h`, etc.) contain a detailed plan of exactly
which platform APIs (`SetupDiGetClassDevs`/`HidD_*` on Windows;
`libudev`/`hidraw` ioctl on Linux) need to be called once access to a
real machine for development and testing becomes available. Until
then, `app` on Windows/Linux will only build and run in
`ZUOYA_USE_MOCK_DEVICE` mode (see `app/Application.cpp` — it already
has an explicit fallback to `MockKeyboardTransport` for any platform
without a confirmed implementation).

---

## General requirements (all platforms)

- **CMake >= 3.21**
- A **C++20**-capable compiler: AppleClang >= 14, GCC >= 11, MSVC >= 19.29
- **Qt 6** (components: Core, Gui, Qml, Quick, QuickControls2)
- **Git** (needed for `FetchContent` to pull GoogleTest — requires
  network access on first configure; see "Building without network
  access" below)

---

## macOS (primary platform)

### Installing dependencies

```bash
# Xcode Command Line Tools (compiler, if not already installed)
xcode-select --install

# CMake and Qt 6 via Homebrew
brew install cmake qt@6

# CMake should find Qt automatically via brew --prefix, but if not —
# set it explicitly:
export CMAKE_PREFIX_PATH="$(brew --prefix qt@6)"
```

### Build and tests

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j

ctest --test-dir build --output-on-failure

# Only a specific test suite of a specific class:
ctest --test-dir build --output-on-failure -R KeyboardProtocolTest
ctest --test-dir build --output-on-failure -R CommandQueueTest
ctest --test-dir build --output-on-failure -R DeviceManagerTest
```

### Running

```bash
# GUI application
./build/app/zuoya-configurator.app/Contents/MacOS/zuoya-configurator

# Diagnostic CLI (see spec, section 5) — list all HID devices
./build/diagnostics/zuoya-diagnostics list

# ...find the keyboard by a name substring (when VID/PID are not yet known)
./build/diagnostics/zuoya-diagnostics list --filter zuoya
```

### Build variants

```bash
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake -S . -B build-relwithdebinfo -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DZUOYA_ENABLE_ASAN=ON
```

### CMake options

| Option | Default | Purpose |
|---|---|---|
| `ZUOYA_BUILD_TESTS` | `ON` | Build unit/integration tests |
| `ZUOYA_ENABLE_DIAGNOSTICS` | `ON` | Build diagnostic utilities (macOS only, see below) |
| `ZUOYA_USE_MOCK_DEVICE` | `OFF` | Force use of the Mock transport |
| `ZUOYA_ENABLE_ASAN` | `OFF` | Enable AddressSanitizer/UBSan on Debug |

### Clean rebuild

```bash
rm -rf build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
```

### macOS permissions for HID access

Starting with Phase 2 the app really does open HID devices via IOKit.
On recent macOS versions the system may prompt for the **Input
Monitoring** permission for the terminal/app the binary is launched
from:

1. System Settings → Privacy & Security → Input Monitoring.
2. Find `Terminal` (or your terminal/IDE) and `zuoya-diagnostics`/
   `zuoya-configurator` in the list, enable the toggle.
3. If the app isn't in the list — run `zuoya-diagnostics list` once
   (macOS usually adds an entry automatically on the first access
   attempt), then enable the permission and run it again.

Symptoms of a missing permission: `diagnostics list` doesn't show the
expected devices, or `watch`/`send` fail with
`OpenFailed`/`PermissionDenied`.

### Common problems

| Symptom | Cause | Fix |
|---|---|---|
| `Could NOT find Qt6` | CMake can't see the Homebrew Qt install | `export CMAKE_PREFIX_PATH="$(brew --prefix qt@6)"` before `cmake -S . -B build` |
| `FetchContent` errors on first configure | No network access (GoogleTest is cloned from GitHub) | See "Building without network access" below |
| `zuoya-diagnostics list` doesn't see the device | Missing Input Monitoring permission | See the section above |
| `app` linking fails with Qt plugin errors at launch | The standard QML runner can't find the plugin path outside the build tree | Run the binary from `build/`, don't copy the `.app` elsewhere until `macdeployqt` is set up (will happen when preparing distribution) |

---

## Windows 10/11

> ⚠️ **`platform/windows` is scaffolding, not a working implementation**
> (Phase 12): `WindowsKeyboardTransport`/`WindowsDeviceDiscovery`
> compile and correctly implement the `core::IKeyboardTransport`/
> `core::IDeviceDiscovery` interfaces, but every method returns
> `Error{ErrorCode::NotImplemented}` — the real hid.dll/SetupAPI call
> isn't written, since it couldn't be verified without access to a
> real Windows machine (see `platform/windows/WindowsKeyboardTransport.h`
> for the implementation plan). The commands below are the expected
> build path already today for `core`/`tests`/`app` (the architecture
> is platform-independent), not verified manually on a real Windows
> machine. Once a real transport implementation exists, this section
> will be updated to reflect fact, not expectation.

### Installing dependencies

- **Visual Studio 2022** (Build Tools is enough) with the "Desktop
  development with C++" workload (provides MSVC >= 19.29 and the
  Windows SDK).
- **CMake >= 3.21** — https://cmake.org/download/ (or via
  `winget install Kitware.CMake`).
- **Qt 6 for MSVC** — via the official online Qt installer
  (https://www.qt.io/download-qt-installer), pick a component like
  `MSVC 2022 64-bit`, or via `aqtinstall` (`pip install aqtinstall`).
- **Git for Windows**.

### Build (expected commands)

Run from the **Developer Command Prompt for VS 2022** (or
`vcvarsall.bat x64` in a regular terminal) so CMake can see MSVC:

```powershell
# Point at the Qt6 install (example for the official installer):
set CMAKE_PREFIX_PATH=C:\Qt\6.8.0\msvc2022_64

cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Debug

ctest --test-dir build -C Debug --output-on-failure
```

`diagnostics/` won't be built on Windows (its `CMakeLists.txt`
deliberately does an early `return()` outside macOS — that section
will appear once `WindowsKeyboardTransport` is ready). `app/` should
build and launch with the full UI (not a placeholder — the whole UI is
already platform-independent, see `ui/`), but with
`deviceViewModel.state` permanently in `Disconnected`/`Error` when
trying to connect to a real device — unless `ZUOYA_USE_MOCK_DEVICE=ON`
is set, in which case the UI is fully functional on top of
`MockKeyboardTransport`.

---

## Linux (x86_64)

> ⚠️ **`platform/linux` is scaffolding, not a working implementation**
> (Phase 12): same situation as Windows above —
> `LinuxKeyboardTransport`/`LinuxDeviceDiscovery` compile and
> implement the interfaces, but return `Error{ErrorCode::NotImplemented}`
> instead of unverified `hidraw`/`libhidapi`/`udev` code (see spec,
> section 2, and `platform/linux/LinuxKeyboardTransport.h` for the
> implementation plan). As with Windows, the commands below are the
> expected path for `core`/`tests`/`app`, not verified on real
> hardware.

### Installing dependencies (Debian/Ubuntu)

```bash
sudo apt update
sudo apt install -y build-essential cmake git \
    qt6-base-dev qt6-declarative-dev qt6-tools-dev
```

### Installing dependencies (Fedora)

```bash
sudo dnf install -y gcc-c++ cmake git \
    qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qttools-devel
```

### Build (expected commands)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Once `platform/linux` gets a real implementation (currently just
scaffolding, see the warning above), accessing `hidraw` without
`sudo` will require `udev` rules (creating a group, adding the user,
`udev` rules for specific VID/PID) — those will be documented here
along with the implementation.

---

## Building without network access

`tests/CMakeLists.txt` uses `FetchContent` for GoogleTest — on the
first configure, CMake clones it from GitHub. On a machine without
network access (or to speed up repeat builds) there are two options:

1. **Disable tests entirely:**
   ```bash
   cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DZUOYA_BUILD_TESTS=OFF
   ```
2. **Point at a local GoogleTest cache** — clone
   `https://github.com/google/googletest` (tag `v1.15.2`) into a
   separate directory ahead of time and pass it via
   `FETCHCONTENT_SOURCE_DIR_GOOGLETEST`:
   ```bash
   cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug \
       -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=/path/to/local/googletest
   ```

---

## Checking core/ compiles without CMake (quick syntax check)

To quickly check that new code in `core/` compiles without errors, you
don't need to go through the full `cmake`+`FetchContent` cycle. Since
`core/` doesn't depend on Qt, an individual `.cpp` file can be
compiled directly:

```bash
clang++ -std=c++20 -Wall -Wextra -Wpedantic -c -I. \
    core/Protocol/KeyboardProtocol.cpp -o /tmp/check.o
```

This is not a substitute for a real build/tests via CMake+CTest (for
example, it doesn't check linking, doesn't run the tests themselves)
— use it as a quick extra step during development, not instead of
`cmake --build`.

---

## Related documentation

- [`ARCHITECTURE.md`](ARCHITECTURE.md) — module layout, why `core/`
  doesn't depend on the OS/Qt, the threading model.
- [`PROTOCOL.md`](PROTOCOL.md) — the device's HID protocol.
- [`TESTING.md`](TESTING.md) — running tests in more detail, mock
  mode, protocol fixtures.
