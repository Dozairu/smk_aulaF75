# Agent Instructions (Dozairu/smk_aulaF75)

## Project and Target Hardware

This repository (`Dozairu/smk_aulaF75`, branch `aulaF75`) is a downstream fork of SMK (Small Mechanical Keyboard firmware) for the original Epomaker x AULA F75:

- MCU: SinoWealth SH68F90A (marked BYK916), 8051 core at 24 MHz SYSCLK, 64 KB flash, 4 KB XRAM
- USB ID: `258A:010C` (bootloader `0603:1020`)
- Wireless SoC: Beken BK3632 connected over EUART0 (`P5.5` TXD, `P5.6` RXD)
- Matrix: 6x15 grid, 81 physical switches (80 keys + encoder press at `[row 0][col 14]`), 80 backlit keys + shared status LEDs at `[0,14]`

This firmware is for the classic SH68F90A model only. It is not compatible with the AULA F75 Ultra (`FFFE:00A9`, ARM WB32FQ95 running QMK).

## Repository Layout

| Path | Contents |
| --- | --- |
| `src/keyboards/aula-f75/` | AULA F75 board files, `kbdef.h`, `kb.c`, `aula_rf.c`, `aula_rgb.c`, `aula_fx.c`, `aula_status.c`, `aula_encoder.c`, `aula_macro.c`, `aula_vialrgb.c`, `vial.json`, `layouts/default/` |
| `src/smk/` | Core firmware: USB HID, matrix scan, tick, sleep, settings, `action.c`, VIA/Vial |
| `src/sino51lib/` | SH68F90 / SH68F89 / SH68F881 HAL drivers (clock, GPIO, PWM, SSP flash, UART, USB, sleep) |
| `tools/` | `flash.py`, `vial_probe.py`, `win_flasher/` (bundled Windows flasher), `smk-console/` (Rust HID debug console), `signalrgb/`, `ucsim/` |
| `utils/` | `check_interrupts.py`, `flash_keep.py`, `vial_definition.py`, `led_geometry_gen.c`, `boot_*.py`, `70-aula-f75-vial.rules` |
| `tests/` | `tests/host/test_action.c` (host gcc tests) and `tests/test_*.py` (patched uCsim simulator tests) |
| `docs/` | Firmware, Vial/VIA, bootloader, platform, and AULA F75 hardware/RE documentation |

## Build, Test, and CI Format Commands

Keyboard firmware builds with SDCC, Meson, and Ninja. On Windows, build natively without WSL (`sdcc`, `meson`, `ninja`, `packihx`, host `gcc` for `led_geometry_gen` and host tests, and `sinowisp` on `PATH`); on Linux and CI, run the same commands inside `nix develop` (which also provides patched `ucsim-sh68f90` and `clang-format`).

Lean release Vial build (recommended):

```sh
meson setup build-vial -Dvia=enabled -Dvial=enabled --buildtype=release -Dautotype=false -Drf_diag=false
meson compile -C build-vial aula-f75_default_smk.hex
```

Prefix commands with `nix develop --command ` when running inside the Nix flake.

Full release Vial build (enables `Fn+Space` auto-type and `Fn+R` radio diagnostics): omit `-Dautotype=false -Drf_diag=false`.

Tests:

```sh
meson test -C build-vial action --print-errorlogs
meson setup build
meson compile -C build aula-f75_default_smk.hex aula-f75_boot.hex
nix develop --command meson test -C build sim-tests --print-errorlogs
nix develop --command env SMK_FIRMWARE="$PWD/build-vial/aula-f75_default_smk.hex" SMK_BOOTLOADER="$PWD/build-vial/aula-f75_boot.hex" meson test -C build-vial sim-tests --print-errorlogs
```

CI formatting checks (`.github/workflows/build.yml`):

```sh
nix develop --command ninja -C build clang-format-check
nix develop --command meson format -c meson.format --check-only --recursive src meson.build meson.options
cargo fmt --check --manifest-path tools/smk-console/Cargo.toml
cargo clippy --manifest-path tools/smk-console/Cargo.toml --all-targets -- -D warnings
```

## Memory and Flash Budget (Lean Release Vial Build)

- Flash: `56,200 / 58,368 B` (`2,168 B` free)
- XRAM: `3,792 / 4,096 B` (`304 B` free)
- Internal RAM: stack starts at `0x27` (`217 B` available, `17 B` largest spare gap)

Flash map (64 KB total):

| Address range | Size | Purpose |
| --- | --- | --- |
| `0x0000-0xE3FF` | `58,368 B` | Firmware code (`0x0000` resets to bootloader; `0xEFFB` holds app trampoline) |
| `0xE400-0xEBFF` | `2,048 B` | Dynamic keymap, macros, encoder, and Vial store (4 x 512 B sectors) |
| `0xEC00-0xEDFF` | `512 B` | Persistent `user_settings` sector |
| `0xEE00-0xEFFF` | `512 B` | Bootloader marker sector (`0xEFFB` trampoline) |
| `0xF000-0xFFFF` | `4,096 B` | Factory USB ISP bootloader (never overwritten by `sinowisp`) |

Check `build-vial/aula-f75_default_smk.mem` after any C or layout change.

## Critical 8051, SDCC, and Hardware Invariants

- Interrupt and overlay safety: `utils/check_interrupts.py` fails the build if any vector in `enum interrupt_index` is unclaimed or if any ISR-reachable function shares SDCC static overlay (`OSEG` / `BIT_BANK`) with main-loop code. Keep sampling and flag-setting in ISRs and report transmission or rendering in main-loop `*_task()` functions. Never dispatch ISR work through function pointers. Use `__reentrant` only where required.
- Interrupt priorities: keep `_ES0` (EUART0) at Priority 3 (`38.3 us/byte` at `260,870 baud`, no SBUF FIFO), `_EPWM0` (PWM0) at Priority 2 (parks all 3 PWM banks inside the `15 us` `0..DUTY1` dead-time window), `_EUSB` (USB) at Priority 1, and `Timer2` at Priority 0.
- Radio enum collision: `rf_link_t` (`0=WIRED, 1=24G, 2=BT`) and wire `rf_slot_t` (`0=24G, 1..3=BT1..3`) collide on value `0`. Always convert via `rf_link_slot()`.
- Interleaved scan and PWM (`MATRIX_INTERLEAVED_SCAN`): `Timer2` fires every `200 us` (`333.3 Hz` full scan and PWM refresh). PWM must stay parked while matrix rows are sampled so LED current does not couple into row sensing. Every 2nd slot (`400 us`) drives `settings_tick()`, `dynamic_keymap_tick()`, `timer_step()`, `via_macro_tick()`, `vial_tick()`, and `indicators_post_update()`. Every 32nd slot (`6.4 ms`) calls `sleep_note_frame()`.
- Status LED cell `[row 0][col 14]`: electrically the encoder click switch, and its RGB slot drives two discrete off-key indicators (Red = Caps Lock LED, Green+Blue = white Esc/F1 status LED). Lighting effects must never write to `[0,14]`.
- P3 PWM loading order and polarity: `aula_rgb_load_column()` rotates P3 channels (`PWM03..05` for row 4 before `PWM00..02` for row 5). Polarity is direct: `DUTY1 = 0xB4 + ch` fixed at init, `DUTY2 = (value << 2) + phase` clamped to `0x04B0`.
- Sleep ordering: `rf_sleep_prepare()` must drain TX before disabling EUART0 so `P0.2` is not left stuck LOW. `user_sleep_wake()` must call `user_gpio_init()` before `rf_sleep_wake()` so `P7.4` and `P4.5` are restored as mode-switch inputs.
- Shared `user_settings` size: do not alter `user_settings` layout without checking all boards in `nvm.c`. AULA F75 reuses existing fields: `ul_effect` (color mode 0-8), `ul_brightness` (scroll direction), `battery_indicator_on` (`IND_STATUS`), `led_color` (`IND_CAPS`), `ul_speed` (`IND_CHARGE`), and `rf_link` (BT slot 1-3).
- Dynamic store version: any change to the Vial/VIA store layout in `src/smk/dynamic_keymap.h` requires bumping the storage version in `src/smk/dynamic_keymap.c` (resets saved layouts on first boot, including under `flash_keep`). If the kept flash range (`58368..60928`, `0xE400-0xEDFF`) changes, keep `KEEP_START`/`KEEP_END` synced across `tools/flash.py`, `utils/flash_keep.py`, and `tools/win_flasher/aula_f75_flasher.c`.
- Vial identity: keep `vial_uid` (`83f6f3c6dbd75a01`) in `src/keyboards/aula-f75/meson.build` and USB serial (`vial:f64c2b3c` in `meson.build`) unchanged for Vial protocol compatibility.
- Raw HID contention: Vial, OpenRGB (VialRGB Direct Mode), and SignalRGB share the single EP2 Raw HID interface (`0xFF60:0x0061`). Active RGB streaming causes Vial to time out until the RGB software stops output ("Lights Off" in OpenRGB is sufficient) or is closed.
- Non-VIA EP0 LED handling: keep the 2-byte `SET_REPORT (OUTPUT)` LED path in `src/smk/usb.c` guarded by `#ifdef VIA_ENABLE` so `sim-tests` (`test_led_report_with_wrong_length_stalls`) keeps passing.
- Compiler warnings: SDCC runs with `--Werror`. Guard optional-feature code (`NO_AUTOTYPE`, `NO_RF_DIAG`) cleanly so disabling them does not trigger unreachable-code errors.
- Flashing and local files: never pass a `full` image to `sinowisp` (it only writes `0x0000-0xEFFF`, preserving the factory bootloader at `0xF000-0xFFFF`). Never commit local firmware dumps (`.hex`, `.bin`, `.bak`) or unrelated untracked local tools.

## Documentation Rules

Keep `README.md`, `docs/keyboards/aula-f75.md`, `docs/keyboards/aula-f75-stock-re.md`, `docs/vial.md`, `docs/vial-roadmap.md`, and `docs/via.md` concise, factual, and in plain technical prose. Update the memory budget numbers when code changes shift them.
