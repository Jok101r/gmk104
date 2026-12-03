# Protocol fixtures

Real data obtained directly from a physical Zuoya GMK104 device
(VID=0x320F, PID=0x5055) over the `usagePage=0xFF60, usage=0x61`
interface, using command `0x12` (`id_dynamic_keymap_get_buffer`, see
`PROTOCOL.md`). Used as the basis for describing the protocol in
`PROTOCOL.md`, not as ready-made test fixtures for `DeviceProtocol` —
`KeyboardProtocol`/`DeviceProtocol` aren't implemented yet (Phase 4).

## dynamic_keymap_buffer_full.bin

- 1008 bytes = the full response to the sequence of requests
  `12 <offset_hi> <offset_lo> <size>` for `offset=0..1007`, `size` up
  to 28 bytes per request (only the data payload, without the
  `[cmd, offset_hi, offset_lo, size]` header of each individual HID
  report — this is already the assembled logical buffer).
- The keymap is the first 960 bytes: four layers of 240 bytes each
  (120 big-endian 16-bit keycodes). The remaining 48 bytes are past
  the end of the keymap. `id_dynamic_keymap_get_layer_count` returns 4.
- Decoding of most values (standard letters/digits/modifiers/media
  keys/numpad) is given in `PROTOCOL.md`, section "Key layout". A few
  values (`0x77xx`, `0x78xx`, `0x7Fxx`, `0x5221`) remain undecoded —
  these are QMK "quantum keycode" ranges, likely custom/macro/RGB
  control keys.
- Captured on: 2026-08-28/29, macOS, via `zuoya-diagnostics`/research
  tools (not part of the main repository, used only for data
  collection).

Once `KeyboardProtocol::decode` exists, this fixture can be used as
the basis for a unit test decoding a real keymap buffer — but the open
protocol questions need to be resolved first (semantics of
`GET_KEYBOARD_VALUE`, the exact matrix geometry, the quantum-code
values), otherwise the test would just be checking data we don't
fully understand.
