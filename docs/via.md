# VIA and Dynamic Keymap Subsystem

SMK supports live key remapping using the VIA protocol over USB Raw HID.

## Overview

Without VIA, changing bindings requires editing `layout.c` and recompiling. The Dynamic Keymap subsystem adds:

- VIA v2 / v3 protocol over USB Raw HID (`0xFF60:0x61`, 32-byte reports). If RGB software is actively driving the same Raw HID endpoint, turn it off before connecting.
- Persistent flash storage with sector validation, write-coalescing, and power-loss protection.
- Zero footprint when disabled (`-Dvia=disabled`, the default).

## Enabling VIA

Configure the build with `-Dvia=enabled`:

```sh
meson setup build -Dvia=enabled
meson compile -C build <keyboard>_default_smk.hex
```

On platforms using flash settings storage, enabling VIA:

- Defines `-DVIA_ENABLE=1` and `-DDYNAMIC_KEYMAP_ENABLE=1`.
- Reserves dynamic keymap sectors in flash directly below the user settings sector.
- Adjusts `--code-size` automatically so firmware code cannot overwrite the keymap sectors.
- Enables Endpoint 2 as a bidirectional Raw HID interface.

## Flash storage and reliability

Dynamic keymap sectors include integrity and wear protections:

- Magic header and version check verify sector boundaries and schema compatibility.
- Checksum validation detects partial or corrupt sector contents across all layers.
- Two-phase atomic commit writes the sector payload with the commit byte erased (`0xFF`), then programs the commit marker (`0xA5`) last. If power drops mid-write, the firmware ignores the uncommitted sector and restores default compiled keymaps.
- Write-coalescing debounces VIA changes in RAM for 1 second before erasing and writing flash, reducing wear during interactive remapping.

Vial (tap dance, combos, key overrides, QMK settings, lighting) builds on top of this store; see [vial.md](vial.md).
