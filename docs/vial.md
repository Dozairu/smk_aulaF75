# Vial

SMK implements the Vial protocol on top of [VIA](via.md). The keyboard serves its own compressed layout definition so no JSON file is needed, and [vial.rocks](https://vial.rocks) in a Chromium-based browser can edit tap-hold, tap dance, combos, key overrides, QMK settings, and lighting on Linux, macOS, and Windows. Saved layouts can be exported and loaded across other Vial keyboards (`File -> Save / Load layout`).

Supported board: AULA F75 (`src/keyboards/aula-f75`).

Vial builds report USB serial `vial:f64c2b3c`, matching the standard Vial serial prefix. Override it with `-Dusb_serial=...` only if needed for custom identification.

## Building and flashing

```sh
nix develop
meson setup build-vial -Dvia=enabled -Dvial=enabled --buildtype=release \
      -Dautotype=false -Drf_diag=false   # optional: frees ~1.35 KB of flash
meson compile -C build-vial aula-f75_default_smk.hex
meson test -C build-vial action          # host gcc tests for src/smk/action.c
```

Flash targets (both write over USB ISP using `sinowisp`):

| Target | Effect |
| --- | --- |
| `meson compile -C build-vial aula-f75_default_flash` | Clean flash; resets keymap, macros, Vial settings, and lighting to defaults |
| `meson compile -C build-vial aula-f75_default_flash_keep` | Reads flash first and preserves saved sectors ([`utils/flash_keep.py`](../utils/flash_keep.py)); aborts if read fails |

`flash_keep` cannot migrate data across a storage version bump. When the storage version changes, the firmware rejects the old store at boot and loads defaults. Export your layout in Vial (`File -> Save current layout`) before upgrading.

For non-root Linux access, `sinowisp` and Vial need permissions in both normal (`258a:010c`) and bootloader (`0603:1020`) modes. On NixOS (`services.udev.extraRules` runs too late for `uaccess`), grant group access:

```nix
services.udev.extraRules = ''
  KERNEL=="hidraw*", ATTRS{idVendor}=="258a", ATTRS{idProduct}=="010c", MODE="0660", GROUP="users"
  KERNEL=="hidraw*", ATTRS{idVendor}=="0603", ATTRS{idProduct}=="1020", MODE="0660", GROUP="users"
  SUBSYSTEM=="usb", ATTR{idVendor}=="258a", ATTR{idProduct}=="010c", MODE="0660", GROUP="users"
  SUBSYSTEM=="usb", ATTR{idVendor}=="0603", ATTR{idProduct}=="1020", MODE="0660", GROUP="users"
'';
```

### Enabling Vial on a board

`-Dvial=enabled` requires `-Dvia=enabled`. A board opts in via its `meson.build` `options` dictionary:

| Option | Meaning |
| --- | --- |
| `vial_uid` | 8 random bytes in hex, fixed forever so Vial recognizes the model |
| `vial_unlock_rows`, `vial_unlock_cols` | Unlock chord coordinates (F75: `Esc + Enter`), held ~5 s when Vial prompts |
| `vialrgb` | `'true'` if the board implements `vialrgb.h` |
| `vial_json` | Definition file (default `vial.json`), compressed by [`utils/vial_definition.py`](../utils/vial_definition.py) |

Boards without `vial_uid` stay plain VIA.

## Supported features

| Vial tab | Support |
| --- | --- |
| Keymap, Layers | 4 layers, all 80 keys plus encoder (`ccw`, `press`, `cw`) |
| Macros | VIA macros including Vial delays and extended keycodes |
| Lighting (VialRGB) | Effect, speed, brightness, color picker, Direct mode (80 LEDs, OpenRGB) |
| Tap Dance | 8 entries: tap, hold, double tap, tap + hold, per-entry tapping term |
| Combos | 8 entries, up to 4 keys each, any output keycode |
| Key Overrides | 4 entries (trigger-down activation; see gaps below) |
| QMK Settings | Magic, Grave Escape, Tap-Hold, Combo, One Shot Keys |
| Matrix tester | Supported when unlocked |

### Key engine

[`src/smk/action.c`](../src/smk/action.c) implements QMK action semantics (tested on host in [`tests/host/test_action.c`](../tests/host/test_action.c)):

- Layers: `MO`, `TG`, `TO`, `DF`, `TT`, `LM`, `OSL`, `LT`, layer mask + default layer, transparent keys.
- Tap-hold (`MT` / `LT` / `TT`): tapping term, permissive hold, hold on other key press, retro tapping, quick tap term.
- One-shot mods and layers with timeout and tap toggle; modded keycodes.
- Tap dance, combos (queued in front of the action engine), and key overrides.
- Quantum keycodes: `QK_BOOT`, `EE_CLR`, Grave Escape, Space Cadet, Caps Word, Repeat, Alt Repeat (built-in QMK pairs), Layer Lock, tri-layer (`FN_MO13` / `FN_MO23`), combo toggle, Magic keycodes, and `RGB_*` / `RM_*` lighting keys.

Vial hides Repeat / Alt Repeat from its key picker when a board has no custom Alt Repeat table; assign them via Any key (`QK_REP`, `QK_AREP`).

### QMK settings

| Tab | Settings |
| --- | --- |
| Magic | Swap Caps/LCtrl, Caps as Ctrl, swap Alt/GUI (L, R), swap Ctrl/GUI (L, R), no GUI, swap `` ` ``/Esc, swap `\`/Backspace, NKRO |
| Grave Escape | Four "always Escape with ..." overrides |
| Tap-Hold | Tapping term, permissive hold, hold on other key press, retro tapping, quick tap term, tapping toggle |
| Combo | Combo term |
| One Shot Keys | Tap toggle, timeout |

### Lighting (VialRGB)

[`aula_vialrgb.c`](../src/keyboards/aula-f75/aula_vialrgb.c) maps VialRGB onto the Aula effect engine. Because Vial only displays QMK effect names, each Aula effect appears twice under the closest QMK names (single color and rainbow):

| Aula effect | Single color | Rainbow |
| --- | --- | --- |
| Solid | Solid Color | Cycle All |
| Horizontal Wave | Gradient Left Right | Cycle Left Right |
| Vertical Wave | Gradient Up Down | Cycle Up Down |
| Radial | Band Spiral Val | Cycle Out In |
| Vertical Rainbow | Band Sat | Rainbow Moving Chevron |
| Key Wave | Band Pinwheel Val | Hue Wave |
| Shimmer | Breathing | Hue Breathing |
| Gaming (WASD) | Alphas Mods | Rainbow Beacon |
| Reactive | Solid Reactive Simple | Solid Reactive |
| Rain | Digital Rain | Raindrops |
| Twinkle | Pixel Rain | Jellybean Raindrops |
| Snake | Pixel Fractal | Rainbow Pinwheels |
| Ripple | Solid Splash | Splash |
| Lake | Solid Multisplash | Multisplash |

The color picker writes color mode `8` (custom): hue indexes the factory color wheel and saturation blends toward white, so Vial's on-screen swatch approximates the physical LEDs. Brightness maps to 10 stock levels and speed maps to 5. Changes made with `Fn` lighting keys are read back by Vial.

The VIA custom lighting menu (channel 3) is omitted in VialRGB builds because Vial cannot display it. Indicator toggles are mapped to custom keycodes in Vial's User tab instead: `IND_STATUS` (`Esc`/`F1` LED), `IND_CAPS` (Caps Lock LED), `IND_CHARGE` (charging / low battery), and `DIR_TOG` (scroll direction).

Direct mode (OpenRGB and SignalRGB):

- Effect ID `1` (`VIALRGB_EFFECT_DIRECT` / `FX_DIRECT`) exposes per-LED HSV control for OpenRGB (`VIALRGB_GET_NUMBER_LEDS = 80`, `VIALRGB_GET_LED_INFO` `0x08 0x44`, `VIALRGB_DIRECT_FASTSET` `0x07 0x42`).
- An 80-entry `__code` ROM table (`vialrgb_leds[80]`) maps indices `0..79` to the 80 backlit ANSI keys (9 packets per frame, excluding keyless holes and unused ISO slots `(3,12)`, `(4,12)`, `(5,10)`).
- OpenRGB shares the `270 B` `direct_rgb[6][15][3]` XRAM frame buffer with SignalRGB (`0xF0`/`0xF1`). A 1-bit `direct_vialrgb` flag keeps static OpenRGB scenes active indefinitely, while SignalRGB retains its ~3 s watchdog timeout.
- Direct packets write straight into `duty_cache` via `aula_rgb_set()` for `333.3 Hz` (`3.0 ms`) PWM updates.
- In OpenRGB on Windows, add the board under `Settings -> QMK (VialRGB Protocol)` with USB VID:PID `258A:010C` (stop any background OpenRGB service holding the local server port if the keyboard does not appear).
- Because OpenRGB, SignalRGB, and Vial share the single `0xFF60:0x0061` Raw HID endpoint, Vial will time out while RGB software is actively driving the keyboard. Turn off the RGB software first before using Vial ("Lights Off" in OpenRGB is sufficient).

## Storage

The dynamic store (4 x 512 B flash sectors at `0xE400`, mirrored in XRAM) appends a Vial block after the encoder map:

| Bytes | Contents |
| --- | --- |
| 32 | QMK settings plus VialRGB hue and saturation (layout in `vial.c`) |
| 8 x 10 | Tap dances (`vial_tap_dance_entry_t`) |
| 8 x 10 | Combos (`vial_combo_entry_t`) |
| 4 x 10 | Key overrides (`vial_key_override_entry_t`) |

Entries use `vial-qmk`'s little-endian wire layout directly. Storage version history in `src/smk/dynamic_keymap.c`: `2` QMK settings, `3` tap dance, `4` combos / key overrides, `5` 32-byte settings block. A version bump resets the store once on boot. Factory reset (`Fn+Esc` held 3 s or `EE_CLR`) clears everything including the Vial store and live engine state.

## Tools

- [`tools/vial_probe.py`](../tools/vial_probe.py): read-only check of the Vial protocol over `hidraw` (VIA/Vial versions, UID, compressed definition compared against `vial.json`, encoder, unlock state, QMK settings, tap dance, combos, key overrides, feature flags, and VialRGB).
- [`utils/flash_keep.py`](../utils/flash_keep.py): reads saved flash sectors before writing a new firmware image.

## Known gaps

See [vial-roadmap.md](vial-roadmap.md) for code sizes and trade-offs.

- Auto Shift and Vial's custom Alt Repeat table are omitted to save code space.
- Key overrides do not activate when a required mod is pressed or a negative mod is released after the trigger key is already down; mods-only triggers are unsupported.
- Mouse keys, MIDI, joystick, steno, Unicode, leader key, swap hands, dynamic macros, and `QK_REBOOT` are not implemented.
- More than 4 layers: each extra layer uses 192 B of XRAM (304 B left) and 192 B of store.
- Stale raw HID reply: an unread request leaves the next host tool one reply behind. `vial_probe.py` drains stale packets on open; for Vial or VIA, replug the keyboard. Clearing a queued EP2 IN packet on the SH68F90 requires a hardware experiment.
- RGB software conflict: if OpenRGB or another RGB app is actively controlling the keyboard on `0xFF60:0x0061`, Vial requests will time out until the RGB software stops output or is closed ("Lights Off" in OpenRGB is sufficient).

## Memory budget (AULA F75 Vial release build)

With `-Dvia=enabled -Dvial=enabled --buildtype=release -Dautotype=false -Drf_diag=false`:

- Flash: `56,200 / 58,368 B` (`2,168 B` free)
- XRAM: `3,792 / 4,096 B` (`304 B` free)

With `autotype` and `rf_diag` turned off, `Fn+Space` and `Fn+R` are no-ops.
