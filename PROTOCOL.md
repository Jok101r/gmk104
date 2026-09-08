# Zuoya GMK104 Protocol

> Work on this document began as part of Phase 3, after the first
> connection to the real device and data collection via
> `zuoya-diagnostics`. Everything below is only what has been confirmed
> by actual HID polling of the device on macOS (IOKit). Anything not
> confirmed is marked as an open question (see the spec, section 48 — do
> not invent the protocol).

> **Unavailable data source: the official "Firmware Update" utility.**
> The manufacturer has an official configurator utility (Windows-only)
> that presumably uses the full command set of the device, including the
> parts not decoded here (reset, macros, screen/knob, saving to EEPROM).
> Capturing its USB HID traffic (e.g. Wireshark + USBPcap on Windows)
> could close most of this document's open questions directly, without
> brute-forcing. At the time of writing the user has no access to a
> Windows machine, so this path has not been taken — if access becomes
> available, this is the fastest way to advance the protocol research
> beyond its current point.

## Screen/backlight/time: the GMK87 protocol (gmk87-node) CONFIRMED on our GMK104

> **Correction.** An earlier version of this section claimed that the
> commands from gmk87-node were "not recognized" by our GMK104 (a stable
> error envelope on `INIT`). This turned out to be an artifact of a
> **bug in `MacKeyboardTransport::open()`** (see "Transport bug found and
> fixed" below), not a fact about the device protocol — the test was
> actually knocking on the wrong HID interface. After the fix, the
> protocol is confirmed directly: both through real captured traffic from
> the official application on our device (`gmk104.pcapng`), and through
> our own read-only reading of the configuration via the fixed transport,
> with a byte-for-byte match of results.

The user found a third-party implementation for a similar keyboard from
the same manufacturer —
[github.com/codedgar/gmk87-node](https://github.com/codedgar/gmk87-node)
(Node.js + a reference Python script, real `.pcapng` dumps for the GMK87),
and then personally captured a `USBPcap` dump (`gmk104.pcapng`, Windows,
official application) directly from our GMK104 during a real session
(reading config, several animated image uploads, time sync).

**`VENDOR_ID=0x320F`, `PRODUCT_ID=0x5055` — shared between the GMK87 and
our GMK104** (same vendor controller/firmware platform).

### Transport bug found and fixed

`MacKeyboardTransport::open()` re-located the `IOHIDDeviceRef` by
`DeviceInfo::interfacePath` ("loc:<id>"), matching **only**
`kIOHIDLocationIDKey`. But `kIOHIDLocationIDKey` identifies the physical
USB port, not a specific HID interface — on the Zuoya GMK104 **all 4
HID interfaces** (regular keyboard, NKRO, interface C 0xFF60/0x61,
interface B 0xFF1C/0x92) have the **same** locationId. Without also
checking `usagePage`/`usage`, `IOHIDManagerCopyDevices()` (an unordered
`CFSet`) could return an interface different from the one requested in
`DeviceInfo` — that is exactly what happened during the first attempt to
open interface B separately from the already long-verified interface C:
the transport actually opened a different interface, and the stable
"error envelope" was real, but belonged to the wrong command on the
wrong interface.

**Fix**: `open()` now additionally checks the `usagePage`/`usage` of the
candidate (when they are set in `DeviceInfo`), not just `locationId`
(see `platform/macos/MacKeyboardTransport.cpp`). Regression checked:
interface C after the fix responds to `GetProtocolVersion` exactly the
same as before the fix (32 bytes, `01 00 ff...`) — all existing data in
this document about interface C remains valid.

### Interface B protocol (0xFF1C/0x92, 64-byte output reports)

```
byte[0]    = 0x04 (report id)
byte[1-2]  = 16-bit checksum (LSB,MSB) = sum(byte[3..63]) mod 0x10000
byte[3]    = command id (1=INIT, 2=COMMIT, 3=PREP_READ, 5=READ_CFG,
             6=CONFIG(write), 0x21=FRAME_DATA(image frame), 0x23=READY)
byte[4]    = data length
byte[5-7]  = 24-bit position (LSB,mid,MSB)
byte[8..]  = data (max 56 bytes)
```

Responses arrive on the INPUT endpoint declared as **8 bytes**
(not 64!) — `byte[0..3]` echo the same header fields, `byte[4..7]` are 4
bytes of payload (for `READ_CFG` this is exactly one 4-byte chunk of
config). This is a key detail that explains why the first (broken-by-
transport) attempt also looked plausibly "wrong" — reading from the
wrong interface, the real code would have expected long responses.

The config is 48 bytes, read via `INIT→PREP_READ×10→COMMIT→READ_CFG×12`
(4 bytes at a time), written via `INIT→CONFIG(0x06, 48 bytes in one
packet)→COMMIT`. Fields (indices within the 48-byte buffer):

| Index | Field |
|---|---|
| 1 | underglow.effect |
| 2 | underglow.brightness |
| 3 | underglow.speed |
| 4 | underglow.orientation |
| 5 | underglow.rainbow (0/1) |
| 6,7,8 | underglow.hue R,G,B |
| 21 | winlock (Win-key lock, 0/1) |
| 28 | led.mode (large LED) |
| 29 | led.saturation |
| 31 | led.rainbow (0/1) |
| 32 | led.color |
| 33 | showImage (0=time, 1=slot1, 2=slot2) |
| 34 | image1Frames |
| 35-41 | time: sec,min,hour,dayOfWeek,date,month,year — **BCD** encoding (`(n/10)<<4 \| (n%10)`), year = `2000+value` |
| 43-44 | frameDuration, little-endian uint16 (ms between animation frames) |
| 46 | image2Frames |

Screen: 240×135, RGB565 big-endian per pixel, frame = 65536 bytes
(rounding 240×135×2=64800 up to a 32KB boundary), transferred in 56-byte
chunks via command `0x21` with a 24-bit position field (`READY(0x23)→
INIT(0x01)→FRAME_DATA(0x21)×N→COMMIT(0x02)`); both slots (image1+image2)
are sent as one continuous stream, one after another.

### Confirmation #1: real traffic from the official application (`gmk104.pcapng`)

Parsed with `tshark` (306,902 packets). The device configuration (4 HID
interfaces) confirms the endpoint layout: interface 3 (`0x83` IN 8
bytes / `0x05` OUT 64 bytes) = interface B; interface 1 (`0x84` IN 32
bytes / `0x06` OUT 32 bytes) = the already-known interface C.

Frequency of command bytes on interface B's OUT endpoint over the
session: `0x01`×8, `0x02`×8, `0x03`×10, `0x05`×13, `0x06`×4, `0x21`×73729
(!), `0x23`×3 — **exactly the same command set** documented by gmk87-node,
without a single unfamiliar command id. `0x21`×73729 is several uploads
of an animated picture/GIF into both slots in a row.

**Airtight confirmation via time**: 4 captured `CONFIG(0x06)` entries
contain the BCD times `22:35:54`, `22:37:47`, `22:40:19`, `22:44:03`
(date `31.08.2026` in all four) — this is the **real time at the moment
of each record**, progressing forward by exactly the same number of
seconds as the relative frame time in the capture (49s → 163s → 315s →
539s). This is not a coincidence — it is literally the application's
clock writing the current time to the device on every operation (a full
read-modify-write: the remaining fields — `effect=1 brightness=4 speed=2
hue=255,255,255 led.mode=0 saturation=9 rainbow=255 color=0` — are
identical across all 4 entries; only the time and
`showImage`/`image1Frames`/`image2Frames` change for the specific image
being uploaded).

### Confirmation #2: our own read-only read via the fixed transport

After fixing `MacKeyboardTransport::open()`, our own C++ code (the same
codebase as production, minus a higher-level layer not yet written)
executed `load_config()` on the live device and obtained:

```
underglow: effect=1 brightness=4 speed=2 orientation=0 rainbow=1, hue=(255,255,255)
led: mode=0 saturation=9 rainbow=255 color=0
showImage=0 image1Frames=73 image2Frames=17
time: 22:48:23, 31.08.2026 (BCD, valid and plausible)
frameDuration=100ms
```

`image1Frames=73, image2Frames=17` match literally the first entry from
`gmk104.pcapng` (frame 11887) — the device still holds the state that
was set during that recording. This is an independent confirmation that
both the captured traffic and our own code see **the same real state of
the same device** through the same protocol.

### Status: WRITE (`CONFIG`/`FRAME_DATA`) confirmed only indirectly

We have not yet sent `CONFIG`/`FRAME_DATA` to the device ourselves — we
only have our own READ and a capture of someone else's (but real, on
this same device) WRITE traffic. The write-packet format is identical
to read (the same `sendWithPosition` header), and the official
application clearly uses it successfully (images actually appeared on
the user's screen), so confidence is high, but our own write→read-back
round-trip experiment (using the same backup→test→verify→restore
methodology as for `id_eeprom_reset`) is still pending before write
should be considered finally confirmed for the production code.

## Screen and knob: physical presence confirmed, protocol — not

**Update (outdated for the screen, still current for the knob).** The
entire section below was written BEFORE the real screen protocol was
found — the second HID channel, interface B (`usagePage=0xFF1C/usage=
0x92`), see the section "Screen/backlight/time: the GMK87 protocol
CONFIRMED on this GMK104" further down this document. The conclusion
"screen not found via custom_get_value/get_keyboard_value on channels
0-8" remains literally true (we were searching the wrong channel —
interface B, not C/custom_get_value), but the section's overall
conclusion ("protocol not found") is outdated — the screen is read/
written normally (`DeviceManager::readScreenConfig`/`writeScreenConfig`/
`uploadImage`, the Screen page in the application). The knob section
below is still current — it has not been separately re-investigated.

**Important correction.** An early version of this document claimed
`screen=false`, based on the fact that no dedicated screen-control
channel had been found during the entire investigation. This was an
inference error of "not found ⇒ does not exist" — the user personally
confirmed that their physical keyboard has a TFT-LCD screen and a
rotary knob in the top-right corner; independently, this is also stated
in seller product descriptions (ZUOYA GMK104 "with Screen & Knob",
tri-mode BT5.0/2.4G/Type-C).

**What was additionally checked.** Via `ioreg -p IOUSB -n "ZUOYA GMK104"
-r -l` (the full tree of the device's USB interfaces, bypassing
`IOHIDManager`, which only sees the HID class) it was confirmed: the
device has exactly **2 physical USB interfaces**, and both are HID class
(`bInterfaceClass=3`): interface@0 (`bInterfaceSubClass=1,
bInterfaceProtocol=1` — boot keyboard) and interface@1
(`bInterfaceSubClass=0, bInterfaceProtocol=0` — generic HID, containing
our 4 usage/usagePage collections B/C/D through one physical interface).
**No separate non-HID-class USB interface (mass storage, vendor-specific,
etc.) for the screen was found.**

**Conclusion:** screen control, if possible over USB at all, must go
through the same VIA-like command channel (interface C) we already use
for RGB/keymap — just through as-yet-unidentified commands/channels.
This is an open question for further research, NOT the absence of a
screen. Possible directions:
- ID `0x09` (`id_custom_save` in VIA terms) responded "meaningfully"
  (echo) during the full 0x00-0xFF sweep, but was not tested with real
  content (see "What was deliberately not tested") — this is probably
  indeed save, not screen, but unverified;
- **Checked (Phase 9) and NOT confirmed:** `custom_get_value` channels
  `0x05`-`0x08` with value_id `0x00`/`0x01` — the device responds (echoes
  channel+valueId), but in every case returns `0x00` instead of a real
  value, the same pattern as the unused channels `0x00`-`0x02` (see
  above). None of these channels look like a "screen channel".
  `id_get_keyboard_value` (`0x02`) with sub-id `0x06`/`0x07` was also
  checked — it gives the same uninterpreted marker `0x40` as every other
  sub-id. The screen was **not found** via `custom_get_value`/
  `get_keyboard_value` in the channel range 0-8;
- screen control might require a different connection mode (BT/2.4G)
  rather than the wired USB-C used throughout this investigation;
- the manufacturer's official "Image Custom Tool" may use a completely
  separate, unverified protocol — comparing it against its real USB
  traffic (if available on Windows) would be the most reliable path.

**Knob (rotary encoder).** `id_dynamic_keymap_get_encoder` (`0x14`)
responded with zeros for every tested `(layer, encoder_id, clockwise)`
— consistent with "no encoder" in VIA terms. But the real key layout
(see below) already contains regular keycodes `AudioVolUp`/
`AudioVolDown` — likely the physical knob on this keyboard is implemented
not as a separate VIA encoder object, but as a regular matrix position
that generates standard keycodes on rotation. This is a plausible but
not fully confirmed hypothesis.

**Wireless mode.** Similar to the screen: physically confirmed
(tri-mode BT5.0/2.4G/Type-C per the product description), but the
protocol for switching/detecting the current communication mode has not
been identified — all investigation in this document was done over a
wired USB-C connection.

**Win/Mac switching.** The keyboard has a hardware switch between
Windows and Mac modifier layouts (confirmed by the user). The command
for reading/switching this mode via the protocol has not yet been
identified — it is not part of `DeviceCapabilities`
(core/Capabilities/DeviceCapabilities.h) until confirmed.

## Device identification (confirmed)

Obtained via `zuoya-diagnostics list` (enumeration of all HID devices in
the system through `IOHIDManagerCopyDevices`, with no assumptions about
the protocol):

| Field | Value |
|---|---|
| Vendor ID | `0x320F` |
| Product ID | `0x5055` |
| Manufacturer string | `RDR` |
| Product string | `ZUOYA GMK104` |
| Serial number | (empty on all interfaces) |

**Important:** the order in which `IOHIDManagerCopyDevices` returns
devices (`CFSet`) is not stable between separate process runs — the
positional index `[N]` from `list` may differ on a repeat run.
Long-term interface addressing in code should go by
`(VID, PID, usagePage, usage)`, not by the index obtained in a previous
`list` call.

## HID interfaces (confirmed)

The device exposes 4 separate HID interfaces under one VID/PID:

| # | usagePage | usage | inLen | outLen | featLen | Role (confirmed) |
|---|---|---|---|---|---|---|
| A | `0x0001` (Generic Desktop) | `0x06` (Keyboard) | 8 | 1 | 64 | Standard boot-keyboard interface (regular input, 6KRO). Not tested for configuration commands (not needed — its role is already clear). |
| B | `0xFF1C` (vendor-defined) | `0x92` | 8 | 64 | 1 | **CONFIRMED: the same command channel as C/D.** An initial attempt with a 64-byte Output payload gave `IOReturn 0xe00002c7` — but that was simply an attempt to write more than the channel accepts; with a 1–8-byte payload, commands `0x01`/`0x02` gave **identical** responses to those on interface C. Behaves cleanly (no duplicate responses, unlike D). |
| C | `0xFF60` (vendor-defined) | `0x61` | 32 | 32 | 0 | **CONFIRMED: the primary/recommended command channel.** VIA-like protocol; RGB Matrix and keymap read/write are confirmed round-trip here (all examples in this document are from this interface). The cleanest behavior (1 response per 1 command). |
| D | `0x0001` (Generic Desktop) | `0x06` (Keyboard) | 64 | 64 | 64 | **CONFIRMED: the same command channel as B/C**, but with a quirk: every sent command receives, in the response window, a real response plus 2 extra error-envelope packets (`01 00 09…`) following it. Not observed during passive listening without writing — i.e. this is triggered specifically by writing, not background noise. Not recommended as the primary channel precisely because of this quirk. |

**Key finding: B, C, and D are NOT three different subsystems, but three
different HID paths to the SAME firmware command processor** (verified
by identical responses to commands `0x01`, `0x02`, `0x0C`, `0x11` on all
three). The likely reason for this duplication is compatibility with
different OS/official-software driver stacks (Windows may use one path,
cross-platform libraries — another). For the `KeyboardProtocol`/
`IKeyboardTransport` implementation, **interface C should be used** as
the primary one — it is the only one that behaves predictably cleanly
across all tests performed.

All 4 interfaces share the same `interfacePath` (`loc:*` matches),
since this is one physical USB composite device with several HID
collections.

## What remains to be determined (see the spec, section 4)

- [x] Vendor ID — `0x320F`
- [x] Product ID — `0x5055`
- [x] List of the device's HID interfaces — 4 interfaces, see the table above
- [x] HID report size (input/output/feature) — see the table above
- [x] Use of Input / Output / Feature Reports — interface C accepts commands via Output report and responds via Input report (confirmed, works reliably for several commands); B/D not verified
- [x] Regular-input interface vs. configuration interface — interface A is regular input; interface C is the **confirmed** configuration/VIA-like channel (RGB + keymap read/write); B/D not investigated
- [x] Separate interface for RGB (if any) — **no separate interface**, RGB is controlled through the same interface C (`custom_get/set_value`, channel=`0x03`)
- [ ] Separate interface for the screen — the screen is **physically present** on the device (confirmed, see "Screen and knob" above), but a separate protocol channel/command for it has not been found despite a targeted sweep (see the relevant section) — status: physically confirmed, not found at the protocol level, not "not applicable"
- [ ] Separate interface for wireless control — the device supports Win/Mac switching (physically confirmed by the user), the switching protocol has not been investigated
- [ ] Support for saving settings to onboard memory — a candidate command (`id_custom_save`=`0x09`) has been identified, but deliberately not invoked (see "What was deliberately not tested")
- [x] Factory reset — `id_eeprom_reset` (`0x0A`) tested with a full backup/restore: the firmware does not implement this command (error envelope, no effect on device state whatsoever) — see "id_eeprom_reset — tested"
- [x] Read/write command format for settings — confirmed for RGB Matrix and the keymap buffer (see sections below); `GET_KEYBOARD_VALUE` and the quantum-keycode ranges remain undecoded
- [x] Presence of a checksum/CRC — **not found**. In no confirmed exchange is there a byte that behaves like a checksum; packets are accepted/rejected based on value validity (example: brightness=200 rejected), not by CRC.
- [x] Presence of a sequence ID — **not found**. Responses correlate with requests by content (cmd/offset/channel echo), not by a separate ID field.
- [x] Presence of command-execution acknowledgment — yes, every command receives a meaningful echo response (or an error envelope for unrecognized ones)
- [x] Mechanism for reading current device state — yes, `id_custom_get_value`/`id_dynamic_keymap_get_buffer` (and, presumably, `id_get_keyboard_value`, though its specific semantics are not disclosed)

## Interface C (`0xFF60/0x61`): controlled command-ID sweep — a strong VIA hypothesis

**Methodology.** Instead of guessing individual commands, a controlled
sweep of one plausible field was performed — the first byte of a
32-byte output report (`cmd = 0x00..0xFF`, the remaining bytes zero),
reading the response within a short window after each send. This is not
random fuzzing of arbitrary bytes (which would be unjustified), but a
sweep of one specific, plausible "command id" field — a technique
explicitly permitted under diagnostic/research mode (spec, sections
5–6).

**Result.** The device responded to **all 256/256** attempts (0 write
errors, 0 full timeouts during the sweep). Responses split into two
clear classes:

1. **Fallback response ("error envelope")** — returned for the vast
   majority of command ids (including `0x00, 0x03, 0x04, 0x06, 0x0A,
   0x0B` and the entire range `0x16`–`0xFF`). With zero payload it looks
   like a fixed packet `01 00 09 00×29`, but it is **not a constant** —
   it is derived from the input buffer. Established precisely, byte for
   byte (test `cmd=0x99` with markers `11 22 33 44 55 66` in bytes 1–6):

     ```text
     TX: 99 11 22 33 44 55 66 00 00 ...
     RX: 01 11 09 33 44 55 66 00 00 ...
     ```

     Rule: `RX = TX`, but **byte[0] is always forced to `0x01`**, and
     **byte[2] is always forced to `0x09`**. All other bytes (including
     byte[1] and byte[3] onward) are a literal echo of what was sent.
     This looks like a typical firmware pattern: the response buffer is
     initialized as a copy of the request, and then the firmware
     overwrites only the "status"(?) and "error code"(?) fields before
     sending it back, without bothering to clear the rest. Hypothesis:
     byte[0]=`0x01` is a "not handled"/status marker, byte[2]=`0x09` is
     an error code (possibly "unknown command"). It is not confirmed
     that these are exactly what these values mean — only the
     echo+overwrite mechanism itself is confirmed.
   - **Separately confirmed:** this is not a periodic heartbeat/
     background stream — with pure listening on the interface for 5
     seconds without a single send, not a single report arrived
     (`watchf 65376 97 5` → empty). So this packet is a real firmware
     response specifically to a concrete (unrecognized) request, not
     background noise.
2. **A "meaningful" response, echoing the command byte** — for 16
   specific command ids, a response arrived whose first byte equals the
   one sent: `0x01, 0x02, 0x05, 0x07, 0x08, 0x09, 0x0C, 0x0D, 0x0E, 0x0F,
   0x10, 0x11, 0x12, 0x13, 0x14, 0x15`.

**Why this looks like VIA.** This set of 16 IDs **exactly** matches the
command id range of the open VIA (QMK) protocol, where:

```text
0x01 id_get_protocol_version
0x02 id_get_keyboard_value
0x03 id_set_keyboard_value
0x04 id_dynamic_keymap_get_keycode
0x05 id_dynamic_keymap_set_keycode
0x06 id_dynamic_keymap_reset
0x07 id_custom_set_value
0x08 id_custom_get_value
0x09 id_custom_save
0x0A id_eeprom_reset
0x0B id_bootloader_jump
0x0C id_dynamic_keymap_macro_get_count
0x0D id_dynamic_keymap_macro_get_buffer_size
0x0E id_dynamic_keymap_macro_get_buffer
0x0F id_dynamic_keymap_macro_set_buffer
0x10 id_dynamic_keymap_macro_reset
0x11 id_dynamic_keymap_get_layer_count
0x12 id_dynamic_keymap_get_buffer
0x13 id_dynamic_keymap_set_buffer
0x14 id_dynamic_keymap_get_encoder
0x15 id_dynamic_keymap_set_encoder
```

Exactly 6 IDs from this range (`0x03, 0x04, 0x06, 0x0A, 0x0B`, plus
`0x00` outside the range) fell into the fallback bucket instead of a
"meaningful" response — this could be related to the fact that we sent
the second byte (argument) as `0x00`, rather than a valid value for
these specific commands (`id_eeprom_reset`/`id_bootloader_jump` in
particular may require special confirmation and deliberately not
respond meaningfully).

**Targeted check of `GET_KEYBOARD_VALUE` (`0x02`) with different sub-ids:**

| sub-id | Hypothesis (VIA) | TX | RX |
|---|---|---|---|
| `0x01` | `id_uptime` | `02 01 00×30` | `02 01 00×14 40 00×15` |
| `0x02` | `id_layout_options` | `02 02 00×30` | *(no response within 400ms)* |
| `0x03` | `id_switch_matrix_state` | `02 03 00×30` | `02 03 00×14 40 00×15` |
| `0x04` | `id_firmware_version` | `02 04 00×30` | `02 04 00×14 40 00×15` |

The byte at offset 16 (`0x40`) is identical across all three responding
cases and **does not change** depending on sub-id — meaning it is
probably **not** the requested value (uptime/matrix state/firmware
version cannot plausibly coincide). This means the naive interpretation
"this is a genuine implementation of VIA GET_KEYBOARD_VALUE" is **not
yet confirmed** — the device may only partially or idiosyncratically
implement a VIA-like protocol (budget-manufacturer VIA clones often
implement only part of the spec, or use their own data format inside a
shared packet structure).

**Repeatability.** The response to `GET_PROTOCOL_VERSION` (`0x01`) is
deterministic when received (`01 00 ff 00×29` twice out of three
attempts with a 300ms window), but is **not 100% reliable in timing** —
one of three attempts got no response within 300ms. In the further
implementation of `DeviceProtocol`/`CommandQueue`, a retry with an
increased timeout will be required (see spec, section 10 — `CommandQueue`
already provides for `timeout`/`retryCount`).

**Targeted check of numbers that look like real values:**

| Command ID | Hypothesis (VIA) | TX | RX | Assessment |
|---|---|---|---|---|
| `0x11` | `id_dynamic_keymap_get_layer_count` | `11 00×31` | `11 04 00×30` (×3, deterministic) | Plausible real value: **4 layers** |
| `0x0C` | `id_dynamic_keymap_macro_get_count` | `0c 00×31` | `0c 10 00×30` (×3, deterministic) | Plausible real value: **16 macros** |
| `0x0D` | `id_dynamic_keymap_macro_get_buffer_size` | `0d 00×31` | `0d 02 00×30` (2 out of 3 attempts, 1 timeout) | **Updated:** the full size field was later confirmed — `02 00` (big-endian) = 512 bytes, see "Macros: read and write confirmed" below |

`0x11` and `0x0C` give small, stable numbers that are plausible for a
real keyboard (not just an echo of zero, and not garbage) — this
significantly strengthens the VIA-compatibility hypothesis beyond mere
ID-range coincidence.

**Check of `id_dynamic_keymap_get_keycode` (`0x04`) with different
coordinates — explained by the error-envelope mechanism.** With a
`layer/row/col` payload, for every tested combination (`0,0,0`; `0,0,1`;
`0,1,0`; `1,0,0`) the device returned a fallback response, not a
keycode. This originally seemed odd (`0,0,0` are valid zero coordinates).
After discovering the "echo + overwrite byte[0]/byte[2]" rule (see
above), this is fully explained: `0x04` simply falls among the command
ids this firmware considers unimplemented (alongside `0x03, 0x06, 0x0A,
0x0B`) — regardless of arguments. There is no contradiction with the
error-envelope mechanism; the question is closed at the mechanics level.
What remains open is only "why exactly these IDs are not implemented"
(hypothesis: the device doesn't support dynamic keymap addressing
through this channel, or supports it through a different command id/
interface).

**Status (updated — see sections below): CONFIRMED for part of the
protocol.** After further targeted testing (not for this top-level
sweep, but of specific commands), direct, reproducible, **round-trip**
confirmation (write → read → value changed → restore → read → value
reverted) was obtained for:

- reading/writing the real key layout via `0x12`/`0x13`
  (`id_dynamic_keymap_get_buffer`/`set_buffer`) — see the "Key layout"
  section below;
- reading/writing RGB Matrix parameters (brightness, effect, speed,
  color) via `0x08`/`0x07` with channel=`0x03` — see the "RGB Matrix"
  section below.

This is no longer "an ID-range coincidence" but confirmed, working,
predictable semantics for specific commands with specific fields. The
device protocol **is currently best described as "mostly VIA-
compatible"**, while:

- key layout addressing goes through a **buffer/offset** (`0x12`/`0x13`),
  NOT through layer/row/col coordinates (`0x04`/`0x05` do not support
  this form — they always fall into the error envelope, see above);
- `GET_KEYBOARD_VALUE` (`0x02`) remains undecoded — it responds
  identically regardless of sub-id, carrying no real semantics (or
  carrying it, but not in the field we checked);
- commands that could irreversibly change device state
  (`id_custom_save`=`0x09`, `id_eeprom_reset`=`0x0A`,
  `id_bootloader_jump`=`0x0B`) were **deliberately not tested** — see the
  spec, section 48, and the "What was deliberately not tested" section
  below.

## Key layout: read and write confirmed (`0x12`/`0x13`)

**Command format** (same in both directions):

```text
TX: [cmd] [offset_hi] [offset_lo] [size] [data, 0x13 only]
RX: [cmd] [offset_hi] [offset_lo] [size] [data]
```

`offset`/`size` are in bytes, not records. A `size` up to 28 bytes fits
in one 32-byte report (4 header bytes + 28 data bytes = 32). Larger
`size` values (16 and 28 were tried — both worked) respond reliably; the
very first failed test with `size=0x1c` (28) is explained by general
device timing unreliability (see below), not a protocol limitation.

**A real keymap was read** (the first 308 bytes, `offset=0`, in 28-byte
chunks, all chunks obtained on the first try). Decoded into QMK-like
16-bit big-endian keycodes:

```text
offset 0-16:      NO, F1, F2, QK_MACRO2 (0x7702), QK_MACRO3 (0x7703), F5, F6, F7,
                   F8, F9, F10, F11, F12, PrintScreen, AudioMute, Grave
offset 32-58:     1,2,3,4,5,6,7,8,9,0, Minus, Equal, Backspace, NO
offset 60-88:     Tab, Q,W,E,R,T,Y,U,I,O,P, LBracket, RBracket, Bslash, NO
offset 90-118:    CapsLock, A,S,D,F,G,H,J,K,L, Scolon, Quote, NonusHash,
                   Enter, NO
offset 120-148:   LShift, Nubs, Z,X,C,V,B,N,M, Comma, Dot, Slash, INT1,
                   RShift, NO
offset 150-238:   LCtrl, LGUI, LAlt, NO, [0x7820=?, presumably an Fn key],
                   Space, [0x7F09=?], AudioMute(dup), Calculator,
                   RAlt, [0x5221=?], RAlt(dup), RCtrl, Left,
                   AudioVolDown, NumLock, KP_Slash, KP_Asterisk, KP_Minus,
                   KP_7,KP_8,KP_9, KP_4,KP_5,KP_6, KP_Plus, KP_2,KP_3,
                   KP_0, AudioVolUp, ScrollLock, [0x7821=?], Insert,
                   Home, Delete, End, PageUp, PageDown, Up, KP_1, Down,
                   Right, KP_Dot, KP_Enter, NO
offset 240-250:   0xFFFF ×6 (looks like end-of-layer/padding)

**Update (LATER FIXED, see below):** ~~`QK_MACRO(N)` = `0x7700 +
N`~~ — this formula turned out to be WRONG, see the "Macro code base
correction" section below. It was initially considered confirmed by
live reading: keys M1/M2 (physically labeled F3/F4, functionally
remapped by the user) read as `0x7702`/`0x7703` in practice, which was
interpreted as "M1 plays macro slot 2, M2 — slot 3" — but this reading
only confirmed a MATCH between the code and the formula, not actual
playback. The upper bound of the range (N=0..15) is because
`id_dynamic_keymap_macro_get_count` really did return 16, which is still
true. Added to the appendix as a separate keycode category ("Macros") in
the "Key layout" section — see `core::protocol::macroKeycodeCatalog()`.

**Macro code base correction (a live PLAYBACK test, not a read):**
binding the PRTSC key to code `0x7702` (expected: plays macro slot 2)
actually played back macro slot **0** on the real device. Checked with 4
more independent codes via test keys F5-F8 with different text macros
in the slots — the formula was confirmed without exception:

```
code = 0x7702 + slot_number     (slot_number: 0-15, code: 0x7702-0x7711)
```

i.e. the real base is `0x7702`, NOT `0x7700` (offset by 2). Codes
`0x7700` and `0x7701` do not play macros on this firmware (assignment
not established — possibly used for something else, not checked). It
follows that M1 (`0x7702`) really plays macro slot **0** ("Macro 1" in
the application), M2 (`0x7703`) — macro slot **1** ("Macro 2"), not 2/3
as previously believed. Fixed in `core::protocol::macroKeycodeCatalog()`
and `KeymapViewModel::applyLayerBuffer()`/`keycodeCatalog()`.
offset 252+:      MediaPrevTrack, MediaPlayPause, MediaNextTrack, Mail,
                   WwwHome, Calculator, WwwSearch, PrintScreen,
                   AudioMute, Grave, 1,2,...,9,0, [0x782A=?], [0x7829=?],
                   Backspace, NO, Tab, [0x7F01=?], [0x7F02=?], [0x7F03=?]
                   (looks like the start of Layer 1 — same physical positions)
```

**The buffer was read in full, offset 0–1007 (1008 bytes), in one
continuous series of requests in 28-byte chunks.** Beyond that,
`offset=1008` was not read — `1008 = 4 × 252`, which **exactly** matches
the confirmed `layer_count=4` (see `0x11` above), if 252 bytes = 126
keycode slots per layer. Observed structure in 252-byte blocks:

| Layer (hypothesis, offset/252) | Byte range | Content character |
|---|---|---|
| Layer 0 | 0–251 | A "clean" readable layout (F1-F12, QWERTY, numpad, media keys) at offset 0–239, then an `0xFFFF` block at 240–251 |
| Layer 1 | 252–503 | Starts with the media row (PrevTrack/PlayPause/NextTrack/Mail/...), looks like an Fn layer with changed top-row positions; an `0xFFFF` block at 480–503 |
| Layer 2 | 504–755 | Again a "clean" readable layout, almost identical to Layer 0, but with different quantum codes in a few positions (compare `0x7826/0x7825/0x7821` here with `0x7702/0x7703` in Layer 0 at the same physical macro-key positions) |
| Layer 3 (partial) | 756–1007 | Starts with a continuation of the readable layout (looks like the layer2/3 boundary doesn't fall exactly at 756 — real data is visible at least up to offset~958), then an `0xFFFF` block, and **starting from offset≈980 — solid zeros (`0x0000`/`KC_NO`)** through the end of the buffer (1007) |

**Important caveat:** the visible "clean" blocks do not align neatly
with the 252-byte boundary in every case (e.g., offset 728 continues
showing a layout starting from F4, not a new table row) — meaning **the
key-matrix traversal order is not a simple row-by-row scan of the
visible physical layout**, but is determined by the controller's actual
matrix wiring (how many rows/columns are physically scanned, including
unused positions). The exact matrix geometry (number of rows/columns)
has not been established and is not required for further work — the
mere fact that the offset↔keycode mapping is stably reproducible and
**reads/writes predictably** is already sufficient for implementing
`KeyMapping`. Bottom line: 4 layers × 126 keycode slots confirmed as the
overall buffer size; the last layer (Layer 3) appears partially or
fully uninitialized (a factory "not set" value — unlike the macro
buffer, where the "erased" state is `0xFF`, here it is `0x00`, i.e. a
different "empty" value for a different buffer — not a contradiction,
just two different defaults for two different structures).

This is **not a hypothetical reconstruction** — this is a direct read of
the device's live memory, fully matching the expected physical layout of
a 104-key keyboard (function row, QWERTY, home row, bottom row,
navigation cluster, full numpad, media keys). Decoding the codes
`0xA5`–`0xB9` as media/system keys (Mute, VolUp/Down, PrevTrack,
PlayPause, Mail, Calculator, WwwHome/Search) comes from the standard QMK
basic keycode table and is **100% consistent** with their physical
positions in the layout (media row near the function row, volume
cluster near the arrow keys).

Values with a `hi` byte of `0x77`, `0x78`, `0x7F` are QMK "quantum
keycode" ranges (custom/layer-tap/RGB-control codes). Most remain
undecoded (`0x7702`/`0x7703` are presumably the user-assigned macro keys
M1/M2; `0x7F01`-`0x7F09` etc. are "CUSTOM(n)", the meaning is not
disclosed even by a third-party layout export, see below).

**`0x7820` — CORRECTED, this is NOT Fn** (the early hypothesis "probably
the Fn key, since it sits between LAlt and Space" was wrong) — **it is
`RGB_TOG`**, see the next section.

**Write confirmed with a round-trip test** (without changing actual
keyboard behavior — the same value that was already there was written
back):

```text
TX (read):  12 00 02 02
RX:         12 00 02 02 00 3a      ← keycode at offset=2 is F1 (0x003A)
TX (write): 13 00 02 02 00 3a      ← write the same value back
RX:         13 00 02 02 00 3a      ← write acknowledged
TX (read):  12 00 02 02
RX:         12 00 02 02 00 3a      ← confirmed: value unchanged (expected)
```

This confirms that `0x13` (`id_dynamic_keymap_set_buffer`) really does
accept a write in the same format as the read. Writing a NON-identical
value was deliberately not tested in this session (did not want to
change the user's real layout without an explicit request — trivial to
do in a future session with the same method).

## Underglow "hotkey" quantum keycodes (`0x7820`-`0x782A`) — CONFIRMED by a live test on hardware

At the user's request ("how do you turn on the underglow lighting on the
keyboard without any software"), the range `0x7820`-`0x782A` was decoded
and **verified on the real device** — hardware hotkey codes for
underglow lighting that the firmware handles LOCALLY on keypress,
independent of the HID command channel (a third, independent lighting
control mechanism — not to be confused with interface B's
`ScreenConfig::underglow*` or the RGB Matrix `DeviceManager::RgbState`
below).

**Sources (two independent, before the live test):**
1. A real dump of this device's layout (`0x12`, see above) — bytes
   `0x7820`/`0x7821`/`0x7829`/`0x782A` physically found at offsets
   158/212/...
2. `zuoya_gmk104.layout.json` (a real export of the user's layout, no
   numeric codes, only names) — the same physical positions are named
   `RGB_TOG`/`RGB_MOD`/`RGB_SPI`/`RGB_SPD`.
3. The official QMK 0.19.0/0.20.0 source (`quantum/keycodes.h`,
   github.com/qmk/qmk_firmware) — the same numbering for the same names,
   4/4 matches with zero discrepancies:

```c
RGB_TOG = 0x7820,
RGB_MODE_FORWARD (=RGB_MOD) = 0x7821,
RGB_MODE_REVERSE (=RGB_RMOD) = 0x7822,
RGB_HUI = 0x7823, RGB_HUD = 0x7824,
RGB_SAI = 0x7825, RGB_SAD = 0x7826,
RGB_VAI = 0x7827, RGB_VAD = 0x7828,
RGB_SPI = 0x7829, RGB_SPD = 0x782A,
```

**Live round-trip test on the real device (not just a read — write +
physical observation of the effect):**

```text
1. readKeymapLayer(0)              → backup the byte at offset=234 (KP_DOT) = 0x0063
2. writeKeymapEntry(0, 234, 0x7820) → write RGB_TOG onto KP_DOT
3. The user physically pressed the "." key on the numpad
4. Observation: the underglow lighting turned COMPLETELY OFF
5. writeKeymapEntry(0, 234, 0x0063) → restored
6. readKeymapLayer(0) → offset=234 = 0x0063, byte-for-byte matches the backup
```

This is the **strongest level of confirmation** in this document for a
quantum code: not just "a byte was written and read back" (as with F1
above), but "the written value actually CHANGED observable device
behavior in a predictable way" — RGB_TOG really does toggle the
lighting, exactly as its name says. `RGB_MOD`/`RGB_SPI`/`RGB_SPD` are
confirmed only by positional matching (the two sources above) — not
tested physically on hardware (by pressing the key). `RGB_RMOD`/
`RGB_HUI`/`RGB_HUD`/`RGB_SAI`/`RGB_SAD`/`RGB_VAI`/`RGB_VAD` are confirmed
ONLY by the QMK source (the same table that gave 4/4 matches above, but
these individual bytes themselves were not checked against either the
device dump or a physical test).

**Update (user observation):** changing the underglow effect/
brightness/speed via ScreenConfig (interface B, "Keyboard lighting"
section in the app) sometimes TURNS OFF the lighting on the device —
apparently, writing these fields affects the same hidden on/off toggle
as the physical RGB_TOG hotkey. The byte for this toggle has not been
found either in the 48-byte ScreenConfig or anywhere else in the
confirmed protocol — programmatically detecting/switching it back
(without pressing the physical key) is currently impossible. A warning
about this has been added in the app next to the Effect/Brightness/
Speed fields (see KeyboardPage.qml).

**Important note on layout geometry:** offset=234 in the test above is
the confirmed position of KP_DOT (numpad), chosen as a safe, easily
restorable key for testing — NOT the factory position of RGB_TOG. The
factory position (offset=158, physically near LAlt/Space — visible in
the dump above) is not yet included in `KeyboardLayoutModel` as a
separate visible key: the key-matrix traversal order does not match the
visible key order (see the warning above about `offset 728` etc.), and
the layout model currently has no geometrically confirmed position for
this specific key. Implemented in the app as a separate "RGB Hotkeys"
section — allows assigning any of these functions to any ALREADY
confirmed (assignable) layout key, via the same `0x13` mechanism used
for normal key remapping.

## RGB Matrix: read and write confirmed (`0x07`/`0x08`, channel=`0x03`)

**Command format:**

```text
GET: TX: 08 [channel] [value_id]           RX: 08 [channel] [value_id] [data...]
SET: TX: 07 [channel] [value_id] [data...]  RX: 07 [channel] [value_id] [data...] (echo of what was accepted)
```

`channel=0x03` was tried (by analogy with VIA's `id_qmk_rgb_matrix_
channel`). Channels `0x00`–`0x02` (custom/backlight/rgblight) respond
with an echo and zero data — it looks like the device does not
implement them (which makes sense: the GMK104 has full per-key RGB
matrix, not simple single-color backlighting).

| value_id | Hypothesis (VIA `rgb_matrix_value`) | Read (before test) | Round-trip test | Read (after restore) |
|---|---|---|---|---|
| `0x01` | brightness | `04` | Wrote `02` → read `02` (change confirmed) → restored `04` → read `04` | `04` |
| `0x02` | effect (lighting-mode index) | `08` | Wrote `01` → read `01` (confirmed) → restored `08` → read `08` | `08` |
| `0x03` | effect_speed | `02` | not changed (read-only test) | — |
| `0x04` | color (Hue, Sat — 2 bytes) | `15 ff` | Wrote `00 ff` (red by Hue) → read `00 ff` (confirmed) → restored `15 ff` → read `15 ff` | `15 ff` |

**This is a complete, symmetric, reproducible round-trip confirmation**:
the value really changes on the device (not just an echo of the request
— when trying to set brightness=`0xc8` (200, outside the plausible
0–4 range), the value stayed at `04`, meaning the device **validates**
input and rejects invalid values rather than blindly accepting
everything). All changes were restored to their original values within
the same session — `id_custom_save` (`0x09`) was not invoked, so nothing
should have been written to the device's non-volatile memory.

**Update — clarified the nature of brightness validation (not
"rejection", but "clamping to a maximum").** In a different session,
independently of the test above, the live device was found with
brightness=`09` (i.e. OUTSIDE the 0–4 range used in the test above — how
exactly it got there is not established; possibly the official software
writes this channel through a different path, not `id_custom_set_
value`). A round-trip on the live hardware with a DIFFERENT starting
point gave a clearer result: `9 → set(0) → read 0 → set(9) → read 4`
(reproduced twice in a row, from independent connections). Since the
value before this write was `0` and the result is `4` (not `0`), this
proves that the device **clamps to a maximum of `4`**, rather than
"rejecting the write and leaving it as before" (the old wording "the
value stayed at 0x04" was written in a situation where the previous
value already matched the maximum, so it did not distinguish between
these two mechanisms). **Conclusion: the real brightness range is
`0–4` inclusive; values `5–255` when written are silently clamped to
`4`; the read value of `09` remains unexplained.** The device was left
at `brightness=4` (could not restore the original `09` via the same
write path).

If the user was watching the keyboard during these tests, the lighting
should have changed (brightness/effect/hue) for a few seconds and then
returned to its original state — visual confirmation would be the final
touch, but even without it, the protocol-level round trip is already
rigorous proof.

**Completeness of RGB Matrix coverage.** Additionally checked `value_id`
`0x05`–`0x08` (all returned zeros — not implemented) and `channel=0x04`
(also zeros). This means the RGB Matrix channel of this device is fully
described by exactly four parameters — brightness, effect, effect_speed,
color — and there are no other backlight configuration channels via
`custom_get/set_value` on this device. This closes the question of
"what else can be configured in RGB" for this protocol channel:
per-key RGB configuration (an individual color for each key, separate
from the global `color`) was not found through this command — likely
per-key coloring (if supported by the "Direct"/"Custom" effect) requires
a separate, not-yet-found mechanism for transferring a full frame (e.g.
via a feature report on interface B, not checked).

## Macros: read (`0x0E`) AND write (`0x0F`) confirmed, format decoded

The same offset/size format as `0x12`. Initially, 16 bytes were read at
`offset=0`: all bytes `0xFF` (the standard "erased flash" pattern,
consistent with the hypothesis "no macros have been recorded yet" —
macro count = 16 slots available, but the buffer is empty).

**Update:** the user provided `macros.pcapng`, a capture of a real
session of EDITING a macro (apparently through a VIA-compatible
configurator; the tool itself is not visible in the capture, only the
HID traffic). This is the first traffic ever captured containing the
`0x0F` command (`id_dynamic_keymap_macro_set_buffer`) — 148 write
packets over the session. Analysis:

- **The macro buffer size is confirmed:** the response to `0x0D`
  (`id_dynamic_keymap_macro_get_buffer_size`) is `0d 02 00...`, i.e. a
  two-byte field `[1:3]` (big-endian) = `0x0200` = **512 bytes**.
  Earlier in this file, byte `0x02` was flagged as "not confirmed to be
  the full size" — now the full value is confirmed.
- **`0x0F` payload format** — same as `0x12`/`0x13`: `cmd(1) +
  offset(2, big-endian) + size(1) + data(size bytes)`, in 28-byte chunks
  (matching `kMaxBufferChunk`, already used in the project for
  `0x12`/`0x13`).
- **A real example from the capture** (frames 13569/13573, offset=0 and
  offset=28):
  ```text
  0f 0000 1c 01 02 e1 01 01 e2 73 61 01 03 e1 64 61 73 64 00 00 00 00 00 00 00 00 00 00 00
  0f 001c 03 00 00 00
  ```
  Data (28 bytes at offset 0): `01 02 e1 01 01 e2 73 61 01 03 e1 64 61
  73 64 00…00`.

**Macro content encoding — NOT a device-specific format, but the
standard QMK/VIA `send_string` escape format** (verified against the
source `quantum/send_string/send_string_keycodes.h` in
`qmk/qmk_firmware`, not from memory):

```c
#define SS_QMK_PREFIX 1
#define SS_TAP_CODE   1   // "\1\1" + keycode byte
#define SS_DOWN_CODE  2   // "\1\2" + keycode byte
#define SS_UP_CODE    3   // "\1\3" + keycode byte
#define SS_DELAY_CODE 4   // "\1\4" + ASCII digits of delay in ms + "|"
```

Byte `0x01` is a "special code follows" prefix, the next byte is the
type (1=tap/2=down/3=up/4=delay), followed by the argument (a regular
keycode byte for tap/down/up; for delay — ASCII digits terminated by
`|`). Any byte outside this escape sequence is a plain ASCII character,
printed as-is (the device's/firmware's internal ASCII→keycode+shift
table is not part of this format).

**The example above, decoded** (byte by byte):

| Bytes | Meaning |
|---|---|
| `01 02 e1` | DOWN(X_LEFT_SHIFT) — hold left Shift |
| `01 01 e2` | TAP(X_LEFT_ALT) — tap left Alt (while Shift is held) |
| `73` | character `s` (with Shift held → `S`) |
| `61` | character `a` (→ `A`) |
| `01 03 e1` | UP(X_LEFT_SHIFT) — release left Shift |
| `64 61 73 64` | characters `d a s d` |
| `00…` | trailing zero bytes (needed as a string terminator; the second packet `offset=28,size=3,data=000000` appends 3 more zero bytes) |

Resulting sequence: hold Shift → tap Alt → type "SA" → release Shift →
type "dasd". This is a meaningful, self-consistent macro — not random
garbage — and its structure exactly matches the official QMK format,
not a hypothetical "proprietary" device encoding.

**A not-fully-explained pattern:** besides this meaningful example, 73
times in a row (at very different intervals — from 0.3s to 28s) the
capture shows this triplet of packets: `10 00...`
(`id_dynamic_keymap_macro_reset`, no arguments) → `0f 01ff 01 ff` (write
`0xFF` to byte `511`, the last byte of the buffer) → `0f 01ff 01 00`
(the same byte → `0x00`). It could not be correlated with any user
action in the capture (keyboard HID reports at that moment do not
correlate in time). Plausible explanations — a housekeeping "heartbeat"/
connection check by the configurator, or a side effect of how the UI
clears the buffer before each edit — but this is a **hypothesis, not a
confirmed fact**, and should not be encoded as protocol behavior.

**Important note on the origin of this confirmation:** the format above
is confirmed by (a) real packet traffic from this device and (b) the
published QMK source — this is substantially stronger than "reading an
empty buffer" (the previous state), but at the time of decoding this was
information from THIRD-PARTY traffic + documentation, not a round-trip
test by this project's code on real hardware.

**Update — implemented in the app:** based on this format,
`core/Protocol/MacroCodec.h/.cpp` was added (encoding/decoding of macro
actions and a whole 512-byte buffer, covered by unit tests, including an
exact round trip of the real example above) and
`DeviceManager::readMacroBuffer()`/`writeMacroBuffer()` (reading/writing
the whole buffer, in `kMaxBufferChunk` chunks, the same fan-out/fan-in
pattern as `readKeymapLayer`/`writeKeymapLayer`). `MacrosViewModel` now
supports "Load from Device"/"Write to Device" for all 16 slots at once.
This is still NOT verified on real hardware by THIS project's code
(mock-only in tests) — the first real write should be done carefully and
its result verified by playing the macro back on the device.

**Update — a round-trip test on real hardware WAS performed, and it
FAILED:** `id_dynamic_keymap_macro_set_buffer` (`0x0F`), despite
correctly echoing offset/size (the device responds "success" with no
error), **does not actually write the data** — the buffer read back
afterward does not change. Confirmed repeatedly, by different methods:

- A full write of all 512 bytes via `writeMacroBuffer()` (19 chunks) —
  reading back within the SAME connection right after the write
  sometimes shows the written data, sometimes immediately `0xFF`
  (unstable); with a completely new connection (`disconnect()` →
  `connect()`, without powering off the keyboard) — **always** `0xFF`
  (i.e. the buffer did not change at all).
- An isolated write of a SINGLE small chunk via
  `writeMacroBufferChunkExperimental()` — fails even an immediate check
  by reading within the same connection.
- For comparison: the same check (write → `disconnect()` → `connect()`
  → read) for the key layout (`0x13`, `writeKeymapEntry()`) **succeeds**
  — meaning the problem is not "RAM writes never survive a reconnect at
  all," but is specific to the macro buffer (`0x0F`).

**Hypotheses tried for the missing step — none helped:**
- `id_custom_save` (`0x09`) after the write — the device responds (echo
  `0x09`, not an error envelope), but persistence still does not appear.
- `id_dynamic_keymap_macro_reset` (`0x10`) BEFORE the write — the device
  responds (echo `0x10`), persistence still does not appear. This is
  the exact `reset → write 0xFF → write 0x00` pattern into byte 511
  noticed in `macros.pcapng` (see above, "A not-fully-explained
  pattern") — reproduced explicitly, no effect.
- A combination of reset + one point chunk (as close as possible to the
  official application's style seen in the capture) — also did not help.

**Update — THE MISSING STEP WAS FOUND AND CONFIRMED:** the cause was not
in WHAT was being sent (the content format was correct from the start),
but in an incomplete WRAPPER around the write. Re-examining
`macros.pcapng` with a focus specifically on the packets AROUND the real
write (frames 13557-13579, not just 13569/13573, which had previously
been analyzed in isolation) revealed the exact sequence:

```text
13557  0d 0000…              → id_dynamic_keymap_macro_get_buffer_size (informational)
13561  10 00…                → id_dynamic_keymap_macro_reset
13565  0f 01ff 01 ff          → write byte 511 (last byte of buffer) = 0xFF  ("transaction start")
13569  0f 0000 1c 01 02 e1…   → real macro content, chunk offset=0
13573  0f 001c 03 00 00 00    → real macro content, chunk offset=28 (terminator+padding)
13577  0f 01ff 01 00          → write byte 511 = 0x00  ("commit")
```

`id_custom_save`, `macro_reset` before the write, and a standalone
"poke" of byte 511 had all been tried before — but NEVER all four steps
in this exact order AND with byte 511 both BEFORE and AFTER the content
(not only before). The 73-fold "not-fully-explained pattern"
reset→0xFF→0x00 (see above) turned out NOT to be a separate heartbeat,
but the very same transactional envelope — it's just that in 72 of the
73 cases there was no real content between the 0xFF and the 0x00 (an
empty transaction), while in this ONE case there was.

**A live round-trip test CONFIRMED the fix**: writing via
`DeviceManager::writeMacroBuffer()` (several slots with different
content: text, Down/Tap/Up, Delay) → `disconnect()` → `connect()` (a
completely new connection) → `readMacroBuffer()` — the buffer matches
what was written byte for byte, including correct content for each slot
when parsed via `decodeMacroBuffer()`.

**Implemented:** `DeviceManager::writeMacroBuffer()` now performs the
whole sequence itself (reset → 0xFF into byte 511 → content → 0x00 into
byte 511) — calling code (`MacrosViewModel`, `ProfilesViewModel`) does
not need to change anything, they still simply call `writeMacroBuffer()`.
Added `core::protocol::CommandId::MacroReset` (`0x10`) and
`encodeMacroReset()`. Verify-after-write (re-read and compare), added
while diagnosing this issue, is kept as a safety mechanism for the
future — if the device ever "lies" about success again, the application
will honestly report it instead of showing a false success.

## Device timing unreliability (important for the future `CommandQueue`)

Under intensive back-to-back command sending, the device sometimes
**does not respond at all** (not an error, not an error envelope —
silence), even for commands that responded reliably in other attempts.
Empirically established:

- A 100–300ms wait window + a 20–200ms pause between commands: a
  noticeable fraction of commands get no response (not isolated — whole
  batches of 40 commands in a row in some runs).
- A ≥600ms wait window + a ≥200ms pause between commands: responds
  reliably, but **not 100% guaranteed** — isolated misses happen even at
  a 500ms pause (see the `GET_PROTOCOL_VERSION` example, 1 timeout out
  of 3 attempts at 300ms).
- The exact same set of commands sent twice in a row with identical
  parameters can completely fail once (0 responses) and completely
  succeed another time (256/256 or 40/40 responses) — meaning failures
  are **not tied to specific command ids**, this is general device/
  channel timing instability, not a sign of an "unsupported command".

**Conclusion for `DeviceManager`/`CommandQueue` (spec, section 10):**
retry with a generous timeout is mandatory (recommendation from this
session's experience: timeout ≥800ms, minimum 2–3 attempts per command),
and a single timeout **should not** be interpreted as "command not
supported" — that mistake was made at least twice in this very session
before the instability was identified and isolated through repeated
testing.

## What was deliberately not tested (knowingly, not out of ignorance)

Per the spec (section 48 — device stability and safety matter more than
the speed of adding unconfirmed features), the following was **not**
checked in this session:

- `id_custom_save` (`0x09`) — writing changes to non-volatile memory.
  Never invoked, so none of the experiments performed (RGB brightness/
  effect/color, keymap write-back) should have persisted after the
  keyboard was powered off.
- `id_bootloader_jump` (`0x0B`) — jump into firmware-update mode.
  Potentially requires physical recovery on failure.

### `id_eeprom_reset` (`0x0A`) — tested (with a full backup/restore)

Unlike `0x09`/`0x0B` above, this command **was tested** — at the user's
direct request and with mandatory backup before and after (methodology:
full backup of the 4 keymap layers + RGB state → send `0x0A` → check for
changes → unconditionally restore the backup → byte-for-byte
verification of the match with the original state).

**Result: the command is not implemented by this firmware.**

```text
TX: 0a 00 00 00 00 00 00 00 00 00 ... (32 bytes, zero argument)
RX: 01 00 09 00 00 00 00 00 00 00 ... (32 bytes)
```

The response is the same "error envelope" (byte[0]=0x01, byte[2]=0x09)
confirmed for ANY unrecognized command (see "Command table format"
above) — meaning the firmware responds to `0x0A` literally the same way
it responds to any unsupported command id, not with a meaningful error
refusal. After sending the command and a 1.5s pause (in case the
operation is asynchronous), all 4 keymap layers and the entire RGB state
(brightness/effect/effectSpeed/hue/saturation) remained **bit-for-bit
identical** to their values before the send — meaning the command not
only did not respond meaningfully, it also produced no observable effect
on the device whatsoever.

**Conclusion: this particular Zuoya GMK104 firmware build has no factory
reset via the HID command interface** (at least not via
`id_eeprom_reset` with a zero argument — the only variant tested; see
below for why further argument brute-forcing for this specific command
was not carried out). The application does not provide a "Factory
Reset" feature for this reason — not because it isn't implemented in the
UI, but because it doesn't exist in the firmware (as far as could be
established experimentally).

Further brute-forcing of non-zero argument values for `0x0A` was
**deliberately not carried out**: unlike sweeping command ids (safe — an
unknown command simply does not execute), sweeping the *arguments* of a
potentially destructive command means sending random "magic" values
AFTER a minimal test already showed a complete lack of effect — there is
no reasoned hypothesis for this (no open VIA/QMK firmware documents
non-standard arguments for `id_eeprom_reset`), and the risk is
undefined. Consistent with the spec, section 48: do not favor "let's try
again with different bytes" for a potentially irreversible operation
without a specific reason to believe it would work.
- Writing OUR OWN real (non-identical) content into the macro buffer
  (`0x0F`) on the live device — the encoding format is now decoded (see
  "Macros: read and write confirmed" above), but confirmation comes from
  third-party captured traffic, not a round-trip test by this project.
- Writing a NON-identical value into the keymap buffer (`0x13`) — the
  round trip was only performed with the original value (see above), to
  avoid changing the user's real layout without an explicit request.
- The `custom_get/set_value` channels `0x00`–`0x02` with writes (only
  reads were done, which showed zeros — presumably not implemented on
  this device).

## Interfaces B and D: the same command processor as C

**Update (closes the open question above):** both interfaces were
additionally tested and turned out to be **the very same** VIA-like
command channel as C — not separate subsystems:

- **Interface B** (`0xFF1C/0x92`): the earlier failure (`SetReport` with
  a 64-byte payload → `IOReturn 0xe00002c7`) is explained by the channel
  not accepting such a large Output report, not by the channel not
  working at all. With a 1–8-byte payload, commands `0x01`
  (`get_protocol_version`) and `0x02` (`get_keyboard_value`) gave
  **identical** responses to those from interface C (`01 00 ff...` and
  `02 00...40...` respectively). Behaves cleanly, no duplicate
  responses.
- **Interface D** (`0x0001/0x06`, 64-byte reports despite the standard
  "keyboard" usage): the same command semantics (`0x0C`→`16`, `0x11`→`4`,
  identical to C), but with a quirk — every sent command receives, in
  addition to the real response, 2 extra copies of the error-envelope
  packet (`01 00 09…`) within the response window. Separately confirmed
  that this is not background noise (5s of passive listening without
  writing → empty) — meaning it is a specific reaction of this interface
  to writing. Because of this quirk, interface C remains the recommended
  one, not D.

**Practical conclusion:** architecturally, `IKeyboardTransport`/
`DeviceProtocol` should allow configuring which `(usagePage, usage)` is
used for the command channel — but the default choice for the
implementation should be **interface C** (the cleanest, most predictable
behavior of the three tested).

## Command table format (updated based on findings)

| Command ID | Direction | Purpose (VIA) | Payload (after cmd byte) | Status |
|---|---|---|---|---|
| `0x01` | Host → Keyboard | `id_get_protocol_version` | (none) | Responds `00 ff`; field meaning not disclosed |
| `0x02` | Host → Keyboard | `id_get_keyboard_value` | sub-id | Responds, but byte[16]=`0x40` does not depend on sub-id — semantics NOT disclosed |
| `0x07` | Host → Keyboard | `id_custom_set_value` | channel, value_id, data | **CONFIRMED** for channel=`0x03` (RGB Matrix): brightness/effect/color — round-trip write works and validates the range |
| `0x08` | Host → Keyboard | `id_custom_get_value` | channel, value_id | **CONFIRMED** for channel=`0x03` (RGB Matrix): returns real current values |
| `0x0C` | Host → Keyboard | `id_dynamic_keymap_macro_get_count` | (none) | **CONFIRMED**: `16` (deterministic ×3) |
| `0x0D` | Host → Keyboard | `id_dynamic_keymap_macro_get_buffer_size` | (none) | Responds `02`; exact value not interpreted (VIA usually uses a 2-byte field) |
| `0x0E` | Host → Keyboard | `id_dynamic_keymap_macro_get_buffer` | offset(2), size(1) | **CONFIRMED**: real buffer read, currently all `0xFF` (empty) |
| `0x0F` | Host → Keyboard | `id_dynamic_keymap_macro_set_buffer` | offset(2), size(1), data | Not tested |
| `0x11` | Host → Keyboard | `id_dynamic_keymap_get_layer_count` | (none) | **CONFIRMED**: `4` (deterministic ×3) |
| `0x12` | Host → Keyboard | `id_dynamic_keymap_get_buffer` | offset(2), size(1) | **CONFIRMED**: reads the real keymap, decoded into a recognizable 104-key layout |
| `0x13` | Host → Keyboard | `id_dynamic_keymap_set_buffer` | offset(2), size(1), data | **CONFIRMED**: round-trip write (with the same value) succeeded |
| `0x04`, `0x05` | Host → Keyboard | `id_dynamic_keymap_get/set_keycode` (layer/row/col addressing) | layer, row, col[, keycode] | **NOT implemented by this firmware** — always an error envelope, regardless of arguments. Use `0x12`/`0x13` instead. |
| `0x14` | Host → Keyboard | `id_dynamic_keymap_get_encoder` | layer, encoder_id, cw | Responds with zeros for any arguments — probably the device has no encoder (expected for the GMK104) |
| `0x03, 0x06, 0x0A, 0x0B` | Host → Keyboard | `set_keyboard_value`, `dynamic_keymap_reset`, `eeprom_reset`, `bootloader_jump` | — | Not implemented, OR deliberately not tested (`0x0A`/`0x0B` are destructive, see above) |
| Everything else (`0x00,0x16`–`0xFF`) | Host → Keyboard | not recognized by this firmware | any | `TX` with byte[0]→`0x01`, byte[2]→`0x09`, the rest echoed (error envelope, see above). Mechanism confirmed byte for byte. |

**Readiness status for `DeviceProtocol`:** commands `0x01, 0x07, 0x08,
0x0C, 0x0E, 0x11, 0x12, 0x13` have sufficient round-trip confirmation to
serve as the basis for the first `KeyboardProtocol::encode/decode`
implementation (Phase 4) — specifically: reading/writing RGB Matrix and
reading/writing the key layout. `0x02` (`get_keyboard_value`) and the
codes `0x77xx/0x78xx/0x7Fxx` in the key layout remain undecoded and
should not be encoded as anything specific pending further research.
Destructive commands (`0x09, 0x0A, 0x0B`) must be implemented last and
only with an explicit, unambiguous confirmation from the user before
being invoked.

## OTA/bootloader interface (usagePage=0xFFEF) — RESEARCH ONLY, NOT IMPLEMENTED

**Source:** `Zuoya GMK104 Firmware Update.exe` (2.3 MB, turned out to be
a .NET/Mono build `USB_OTA.exe` v1.0.0.7, a "Telink" tool shared by
keyboards/mice from many brands on Telink chips) — fully decompiled into
readable C# via `ilspycmd` (not manually disassembled, so the code below
is effectively source code, not a reconstruction).

**Why this is not a generic template but specifically our protocol:**
the UI form shows demo VID/PID (`248A`/`5B49`) by default, but
`usb_Form_Load()` first calls `load_param()`, which overwrites these
fields with bytes from an **embedded resource** `param_128K`. The
resource was unpacked and checked directly (base64 → bytes): bytes
`[64:68]` = ASCII `"320f"`, `[68:72]` = ASCII `"5055"` — **matching byte
for byte** the confirmed VID/PID of this keyboard. Bytes `[72:74]` =
ASCII `"05"` (HID Report ID = 5), bytes `[80:84]` = ASCII `"FFEF"`
(usagePage) — i.e. this is a **third** HID interface, separate from C
(`0xFF60/0x61`) and B (`0xFF1C/0x92`), assigned specifically to OTA/
firmware update.

**NOT verified:** whether interface `0xFFEF` is present during normal
keyboard operation, or requires a separate entry into bootloader mode
(e.g. via `id_bootloader_jump` = `0x0B` on interface C, which this
project deliberately did not test as destructive — see the table
above). Nothing described below has been confirmed on real hardware —
this is static analysis of a third-party decompiled tool, not an
experimental round trip like the rest of the protocol in this file.

### Packet format

Report ID = `5` (byte 0 of the send/receive buffer). Writing is done via
direct `FileStream.Write` on the HID handle (not `HidD_SetOutputReport`/
`SetFeature`, though both functions are imported and used for separate
frames/feature reports elsewhere in the same tool).

| Cmd | Purpose | Request payload | Response payload |
|---|---|---|---|
| `0x01` | Get firmware version + CRC | `[1]=0, [2]=0` | `[1]=1,[2]=8,[3]=0,[4:8]=version(u32 LE),[8:12]=crc(u32 LE)` |
| `0x02` | OTA (firmware write), see the three sub-steps below | — | on completion: `[1]=2,[2]=3,[3]=0,[4]=6,[5]=0xFF,[6]=result` (`0`=success, otherwise an error code) |

**`0x02`, "start" sub-step:** `[1]=2,[2]=0,[3]=1,[4]=0xFF` — one packet,
puts the device into data-receiving mode.

**`0x02`, "data" sub-step** (repeated until all blocks are sent): up to
3 records of 20 bytes each in `[3:...]`, `[1]` = actual length (≤60).
Each record: `[u16 LE block index][16 bytes of firmware data][u16 LE
CRC16 of the previous 18 bytes]`. A block = 16 bytes of firmware; the
index increments by one per block, regardless of the fact that up to 3
blocks fit in one packet at once.

**`0x02`, "finish" sub-step** (when there isn't enough data left for
another packet, i.e. the entire firmware has been sent): `[1]=6,[2]=0,
[3]=2,[4]=0xFF,[5:7]=last_block_index(u16 LE),[7:9]=(65536-
last_index)(u16 LE)`.

### Checksum

CRC16 over the 18-byte record (index+data) — standard **CRC-16/MODBUS**:
init=`0xFFFF`, polynomial `0x8005` in reflected form (`0xA001`), input/
output reflection, no final XOR. Does not match the additive 16-bit
checksum of interface B (`ScreenProtocol.cpp`) — this is a separate,
self-contained protocol with its own checksum.

### Why this is NOT implemented in the application

By the user's decision — deliberately research-only, without adding
firmware-update functionality:
- the cost of a mistake is fundamentally different from everything else
  in this project (RGB/screen/keymap are reversible; a failed write to
  the bootloader's flash could irreversibly "brick" the device);
- not a single byte of the protocol above has been verified on a real
  device — only static analysis of someone else's decompiled binary;
  spec §48 forbids encoding unverified protocol behavior as confirmed;
- the way to enter bootloader mode is unclear (interface `0xFFEF`
  apparently is not part of the device's normal HID descriptor).

If this direction is needed in the future — it must start ONLY with
`0x01` (reading the version, safe, does not write to flash) on a real
device, and only after that — with explicit, separate user confirmation
— proceed to `0x02`.
