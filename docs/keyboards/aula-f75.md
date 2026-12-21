# Epomaker x AULA F75 (Classic Model)

Hardware and firmware reference for the original Epomaker x AULA F75 port in `src/keyboards/aula-f75/`. This does not apply to the AULA F75 Ultra (`FFFE:00A9`, Westberry WB32FQ95 ARM Cortex-M running QMK).

For stock-firmware disassembly tables, internal addresses, and BK3632 probing notes, see [aula-f75-stock-re.md](aula-f75-stock-re.md).

## Identity and status

| Item | Value |
| --- | --- |
| MCU | SinoWealth SH68F90A (marked BYK916), 8051 core at 24 MHz SYSCLK |
| Flash | 64 KB total: 61,440 B application + 4,096 B factory ISP bootloader (`0xF000-0xFFFF`) |
| XRAM | 4,096 B |
| USB VID:PID | `258A:010C` (ISP bootloader `0603:1020`) |
| Wireless SoC | Beken BK3632 over EUART0 (`260,870 baud`, 8N1) |
| Matrix | 6 rows x 15 columns = 90 coordinates, 81 switches (80 keys + encoder press) |
| Backlight | 18 hardware PWM channels (6 rows x R/G/B), 80 backlit keys + shared `[0,14]` status LED |

Supported features:

- [x] Key scan (interleaved column scan at 333.3 Hz, eager press, 12 ms per-key release debounce)
- [x] Rotary encoder (quadrature rotation on `P0.5`/`P0.6`, press on `[row 0][col 14]`)
- [x] VIA and Vial protocol 6 (4 layers, tap-hold, tap dance, combos, key overrides, macros, QMK settings)
- [x] Per-key RGB matrix + VialRGB + SignalRGB (`0xF0`/`0xF1`) + OpenRGB Direct Mode (80 keys)
- [x] Discrete Caps Lock and `Esc`/`F1` white status indicators (`[row 0][col 14]`)
- [x] Charger detection (`P3.4`, `P7.6`, `P7.7`) and wireless battery gauge (`Fn+B`)
- [x] Wireless 2.4 GHz and Bluetooth (`aula_rf.c`, ACK-paced reports with lost-frame healing)
- [x] Power-down sleep (`user_sleep.c`, verified on hardware for USB suspend and wireless inactivity including `0x0C`/`0x0B` radio sleep + 20 ms `P0.2` wake pulse; sleep current draw unmeasured)

## Default keymap and shortcuts

The base layer (`src/keyboards/aula-f75/layouts/default/layout.c`) is standard 75% ANSI with the encoder mapped to Mute (press) and Volume Down/Up (rotation). Building with `-Dfn_row_media=true` swaps plain `F1`/`F2` and `F7`-`F12` with screen brightness and media keys.

Default `Fn` layer and special keycodes (`src/keyboards/aula-f75/kb.c`):

| Shortcut / Keycode | Action |
| --- | --- |
| `Fn+Esc` (`FACTORY_RST`) | Hold 3 s to reset settings, keymap, macros, Vial settings, and key engine state |
| `Fn+F1` / `Fn+F2` | Screen brightness down / up |
| `Fn+F7` / `Fn+F8` / `Fn+F9` | Media previous / play-pause / next |
| `Fn+F10` / `Fn+F11` / `Fn+F12` | Mute / volume down / volume up |
| `Fn+` `` ` `` (`RF_PAIR`) | Restart pairing on the active wireless transport (2.4 GHz or current BT slot) |
| `Fn+1` / `Fn+2` / `Fn+3` (`LNK_BT1..3`) | Select Bluetooth slot 1-3; pressing the active slot restarts pairing |
| `Fn+Del` / `Fn+End` | Insert / Home |
| `Fn+Q` / `Fn+W` / `Fn+E` | Switch OS mode to Android / Windows / Mac (`OS_IOS` is available in Vial; Mac/iOS swap Alt and GUI) |
| `Fn+T` (`WASD_SWAP`) | Toggle WASD / arrow key swap |
| `Fn+LWin` (`WIN_LOCK`) | Toggle Windows key lock |
| `Fn+U` / `Fn+I` / `Fn+O` | Print Screen / Scroll Lock / Pause |
| `Fn+[` / `Fn+]` (`BRI_DN` / `BRI_UP`) | Decrease / increase RGB brightness (10 levels) |
| `Fn+,` / `Fn+.` (`FX_PREV` / `FX_NEXT`) | Previous / next RGB effect |
| `Fn+/` (`CLR_NEXT`) | Cycle RGB color (7 fixed colors, then rainbow) |
| `Fn+RShift` (`DIR_TOG`) | Toggle RGB scroll direction |
| `Fn+Left` / `Fn+Right` (`SPD_DN` / `SPD_UP`) | Decrease / increase RGB speed (5 levels) |
| `Fn+B` (`BAT_SHOW`) | Hold to show battery charge on `1`-`0` (green >50%, orange <=50%, red <=20%) |
| `Fn+Space` or `Fn+Encoder Press` (`MACRO_TG`) | Toggle auto-type keep-awake mode (when built with `-Dautotype=true`) |
| `Fn+R` (`RF_DIAG`) | Toggle wireless diagnostic overlay on `1`-`0` (when built with `-Drf_diag=true`) |

Additional custom keycodes assignable in Vial: `OS_IOS`, `IND_STATUS` (toggle `Esc`/`F1` LED), `IND_CAPS` (toggle Caps Lock LED), `IND_CHARGE` (toggle charging / low-battery indicator), plus `QK_BOOT`, `EE_CLR`, and `RGB_*` / `RM_*` lighting keycodes.

## Hardware pinout and matrix

All pins are active-LOW for matrix scanning (columns driven LOW one at a time, rows read as inputs with pull-ups). Row sensing packs bits 0-5 as `(P7 & 0x0F) | ((P5 << 1) & 0x30) | 0xC0`.

| Function | Pins / Mapping |
| --- | --- |
| Matrix rows 0-5 (inputs, pull-up) | `P7.0`, `P7.1`, `P7.2`, `P7.3`, `P5.3`, `P5.4` |
| Matrix cols 0-14 (outputs, scan order) | `P6.0..P6.7`, `P5.0`, `P5.1`, `P5.2`, `P5.7`, `P4.0`, `P4.2`, `P4.3` |
| Backlight PWM (rows 0-1, ch 0-5) | `PWM20..PWM25` (`P1.0..P1.5`) |
| Backlight PWM (rows 2-3, ch 6-11) | `PWM10..PWM15` (`P2.0..P2.5`) |
| Backlight PWM (row 4, ch 12-14) | `PWM03..PWM05` (`P3.3..P3.5`) |
| Backlight PWM (row 5, ch 15-17) | `PWM00..PWM02` (`P3.0..P3.2`) |
| Encoder rotation | `P0.5`, `P0.6` (quadrature inputs) |
| Encoder press | Matrix `[row 0][col 14]` (index 84) |
| Wireless EUART0 | `P5.5` (TXD), `P5.6` (RXD), `MAPPING = 0x00` |
| Wireless handshake | `P0.2` (MCU->BK3632 TX request, active LOW), `P4.7` (BK3632->MCU ready, active HIGH) |
| Mode slide switch | `P7.4`, `P4.5` (`P7.4=0` -> 2.4 GHz; `P7.4=1, P4.5=1` -> USB; `P7.4=1, P4.5=0` -> BT) |
| Power and charger | `P3.4` (VBUS sense, active HIGH), `P7.6` (charger enable, active LOW), `P7.7` (charging status, active LOW) |
| Unassigned pins (kept at stock init) | `P0.0`, `P0.1`, `P4.1`, `P4.4` (plus `P0.7` driven HIGH on sleep park) |

Consolidated GPIO setup from stock firmware (`user_init.c`):

- Direction (`CR`, 1 = output): `P0CR=0x9C`, `P1CR=0x3F`, `P2CR=0x3F`, `P3CR=0x3F`, `P4CR=0x4D`, `P5CR=0x87`, `P6CR=0xFF`, `P7CR=0x60`
- Pull-ups (`PCR`): `P0PCR=0xF8`, `P1PCR=0x3F`, `P2PCR=0x3F`, `P3PCR=0x3F`, `P4PCR=0x6F`, `P5PCR=0x9F`, `P6PCR=0xFF`, `P7PCR=0xDF`
- Initial `P0`: `0x1C`

Topology notes:

- Unlike the NuPhy Air60 (which drives LED columns with PWM and talks to its BK3632 over bit-banged SPI), the AULA F75 drives the 6x3 RGB rows via PWM and uses the 15 matrix columns as multiplex strobes.
- The SH68F90 hardware SPI pins (`P7.1..P7.4`) are used by matrix rows 1-3 and the mode switch, so wireless uses EUART0 exclusively.
- Out of 90 matrix coordinates (`col * 6 + row`), 6 are keyless grid holes (`(0,1)`, `(5,3)`, `(5,4)`, `(5,6)`, `(5,7)`, `(5,11)`), `[0,14]` is the encoder click + status LED cell, and ANSI layout leaves `(3,12)`, `(4,12)`, and `(5,10)` unpopulated, giving 80 backlit keys.
- In `aula_rgb_load_column()`, the P3 PWM registers load in rotated order (`PWM03..05` for row 4, then `PWM00..02` for row 5).

## RGB engine, interleaved scan, and direct RGB

### PWM polarity and duty calculation

Stock PWM configuration (`user_init.c`, `aula_rgb.c`):

- Period: `0x04B0` (`1,200` ticks = `100.0 us` at 12 MHz, `PWM00CON = 0x89`).
- Polarity is direct (non-inverted): `DUTY1` is written once at boot with a per-channel phase offset `0xB4 + channel` (`channel = row * 3 + color`), staggering the 18 rising edges by one tick each.
- `DUTY2 = (value << 2) + phase`, clamped at `0x04B0`. Value `0` produces zero width (`DUTY2 = DUTY1`); value `255` produces `1,020` ticks (85% duty).
- `duty_cache[15][18]` (`540 B` XRAM) holds pre-computed 16-bit duties. `aula_rgb_set()` skips disabling `ET2` and rewriting XRAM when all three color duties for a cell already match `duty_cache`.

### Interleaved column scan (`MATRIX_INTERLEAVED_SCAN`)

In `src/smk/tick.c`, `src/smk/matrix.c`, and `indicators.c`, key scanning and PWM column multiplexing share a uniform `200 us` (`5,000 Hz`, `RELOAD_INTERLEAVED = 0xFE70`) `Timer2` tick:

1. On each `200 us` tick (`col = 0..14`), `indicators_subframe()` parks PWM (`0x81`).
2. `matrix_scan_col(col)` drives column `col` LOW, waits `6 us` for row pull-ups to settle, reads rows twice `2 us` apart with a `sample1 == sample2` glitch filter while LEDs draw 0 mA, and updates `matrix_debounced[col]`.
3. `aula_rgb_load_column(col)` writes the 18 `DUTY2` registers for that column and `indicators_pwm_enable()` starts all three PWM banks (`PWM00CON`, `PWM10CON`, `PWM20CON`) in a 12-instruction (`< 1 us`) `__critical` lockstep before arming `PWM_INT_ENABLE`.
4. `_INT_PWM0` (Priority 2) fires when `PWM0` wraps at `100.0 us` inside the `0..15 us` (`CNT < DUTY1`) dead-time window, parks all three banks, and deselects all 15 column pins.
5. Every 2nd `Timer2` slot (`400 us`) advances `settings_tick()`, `dynamic_keymap_tick()`, `timer_step()`, `via_macro_tick()`, `vial_tick()`, and `indicators_post_update()`. Every 32nd slot (`6.4 ms`) calls `sleep_note_frame()`.
6. Full-matrix scan and RGB refresh both run at `333.3 Hz` (`3.00 ms`). Press events register eagerly (`0 ms` debounce); release uses a 2-bit per-key vertical counter (`30 B` XRAM) requiring 4 consecutive released scans (`12.0 ms`). Multi-key deltas within one scan coalesce into a single HID report (`model_begin_report_batch()` / `model_end_report_batch()`).

### Onboard effects (`indicators.c`)

Effect math runs in the main loop (`indicators_render()`), paced by `400 us` sub-ticks (`regen_steps_pending`), repainting one cell per subframe (~36 ms full sweep at `27.7 Hz`).

| ID | Name | Source / Behavior |
| --- | --- | --- |
| `0` | `FX_RADIAL` | Shared geometry + stock 192-hue wheel |
| `1` | `FX_HWAVE` | Shared geometry + stock 192-hue wheel |
| `2` | `FX_VWAVE` | Shared geometry + stock 192-hue wheel |
| `3` | `FX_SOLID` | Solid color (`0..6` stock palette, `7` wheel, `8` VialRGB custom) |
| `4` | `AULA_FX_REACTIVE` | Per-key press decay (`spark_decay_react[5] = {3, 5, 8, 14, 24}`) |
| `5` | `AULA_FX_RAIN` | Per-column falling droplet with LFSR respawn |
| `6` | `AULA_FX_TWINKLE` | Random key sparks |
| `7` | `AULA_FX_SNAKE` | Bouncing boustrophedon trail |
| `8` | `AULA_FX_RIPPLE` | Concentric ring table (`CODE 0x2959`) from center `(7, 2)` |
| `9` | `AULA_FX_LAKE` | Default effect. Up to 4 simultaneous struck-key ripples using row-weighted distance `dc + 2*dr` and `spark_decay_lake[5] = {8, 14, 24, 36, 48}` |
| `10` | `AULA_FX_KEYWAVE` | Rotating angular wave (`CODE 0x9FEA`, 128-hue palette `CODE 0x2D6D`) |
| `11` | `AULA_FX_VRAINBOW` | Vertical rainbow (`fx_phase192` wraps at 192 to avoid hue jumps) |
| `12` | `AULA_FX_GAMING` | Esc, WASD, and arrow cluster (`CODE 0xCAFC`) |
| `13` | `AULA_FX_SHIMMER` | Per-key phase offsets (`CODE 0x2A2E` / `0x2AAC`) with 96-step breath ramp |
| `14` | `AULA_FX_OFF` | Backlight off (status indicators still render when active) |

`aula_fx.c` also transcribes `CODE 0xC500` (90 bytes for columns 0-14) to test key presence and map electrical columns to spatial columns (correcting the row-4 ISO slot permutation).

### Status indicators (`aula_status.c`)

Position `[row 0][col 14]` drives two off-key single-color LEDs through its RGB channels:

- Red channel: Caps Lock LED (left of the Caps Lock key).
- Green + Blue channels: white status LED between `Esc` and `F1` (intensities add together).

Because the `Esc`/`F1` LED is single-color white, states are encoded as cadence patterns stepped every ~37.9 ms wrap-around: 1 flash (wired), 2 flashes (2.4 GHz), 3 flashes (Bluetooth), fast blink (pairing), breath (linked or charging), 2 long flashes (link lost), fade out/in (sleep), bright pulse (low battery), steady glow (charge complete).

Rendering priority at `[0,14]` and overlays: status indicators, `Fn+B` battery bar, Bluetooth slot pairing flash, `Fn+R` diagnostic overlay, auto-type heartbeat, and confirmation blinks run ahead of background effects so effects never corrupt status LEDs.

### Per-key direct RGB (SignalRGB and OpenRGB)

SignalRGB and OpenRGB share the `270 B` `direct_rgb[6][15][3]` XRAM buffer on Raw HID interface `0xFF60:0x0061` (`src/smk/via.c`, `src/smk/raw_hid.c`, `src/keyboards/aula-f75/aula_vialrgb.c`):

| Aspect | SignalRGB (`0xF0` / `0xF1`) | OpenRGB (`VialRGB Direct Mode`, Effect ID `1`) |
| --- | --- | --- |
| Wire protocol | Custom `0xF0` / `0xF1`, fire-and-forget (returns `false`, no IN reply) | Vial `0x07 0x42` (`VIALRGB_DIRECT_FASTSET`), echoes 32 B IN reply |
| Packet payload | 9 RGB888 triples/packet across 90-slot 6x15 grid (10 packets/frame) | 9 HSV888 triples/packet across 80 physical keys (`vialrgb_leds[80]`, 9 packets/frame) |
| MCU conversion | Direct copy to `direct_rgb` and `duty_cache` | Shift-based `hs_to_rgb()` (`>> 8`, zero divisions) + `aula_rgb_wheel()` |
| Host plugin / setup | `tools/signalrgb/Aula_F75_SMK.js` | OpenRGB `Settings -> QMK (VialRGB Protocol)`, VID:PID `258A:010C` |
| Timeout watchdog | ~3 s (`480` frames) reverts to onboard effect | None while selected (`direct_vialrgb = 1`, supports static scenes) |

Incoming direct-mode pixels call `aula_rgb_set()` immediately whenever no status overlay owns the cell, giving `3.0 ms` (`333.3 Hz`) PWM response. `raw_hid_receive_irq()` defers copying `EP2_OUT_BUF` to `raw_hid_task()` in the main loop so multi-packet bursts stay tear-free, and `rf_radio_on()` calls `indicators_direct_clear()` when switching to wireless so stale host frames do not persist. On Windows, if OpenRGB does not list the board, stop any background OpenRGB SDK service holding the port.

Because RGB software and Vial share the single `0xFF60:0x0061` Raw HID endpoint, Vial will time out while OpenRGB or another RGB app is actively controlling the keyboard. Turn off the RGB software first before opening Vial ("Lights Off" in OpenRGB is sufficient).

## Wireless (`aula_rf.c`, BK3632 over EUART0)

The SH68F90A talks to the BK3632 over EUART0 at `260,870 baud`, 8N1 (`Fsys = 24 MHz`, `SCON = 0x50`, `SBRTH = 0xFF`, `SBRTL = 0xFB`, `SFINE = 0x0C`, `PCON |= 0x40` for `SSTAT = 1` with ISR clearing `SCON & 0xE0`).

Because the SH68F90 has no FIFO behind `SBUF` (one byte every `38.3 us`) and `Timer2` runs matrix scans, `_INT_EUART0` must stay at Priority 3 (`IPH1 |= _ES0; IPL1 |= _ES0`). At equal priority, scans drop 8 bytes per pass.

### Wire protocol and active frames

Checksum in both directions: `(0x55 - sum_of_preceding_bytes) & 0xFF`.

TX frames (`[0x01, cmd, ...]`, built only when `P4.7` is HIGH, with `P0.2` held LOW output during TX):

| Cmd | Len | Payload and role |
| --- | --- | --- |
| `0x01` | 6 | Link select / pairing: `[2] = flag` (`0` select, `1` pair), `[3] = rf_slot_t` (`0` 2.4 GHz, `1..3` BT1..3) |
| `0x02` | 30 | Keyboard / NKRO HID report (28 B queue slot, no Report ID byte) |
| `0x03` | 13 | Consumer / System / Mouse HID report (11 B queue slot, Report ID stripped) |
| `0x06` | 6 | Status probe (`01 06 00 00 00 4E`) |
| `0x09` | 32 | Push BT names (`"AULA-F75 3.0 KB "` and `"AULA-F75 5.0 KB "`) at startup |
| `0x0B` | 6 | Wired switch cleanup / connected sleep param `0`; disconnected sleep param `1` |
| `0x0C` | 6 | Radio sleep notification (`tx[2]=8, tx[3]=7`, sent before `0x0B 0` when connected, matching `0xAE50`) |
| `0x0D` | 6 | Damped battery percentage |
| `0x0E` | 6 | Wired mode active notification |
| `0xF0` / `0xF1` | 6 | ACKs for RX `0x03` and non-8 `0x08` frames |

Note the enum trap: `rf_link_t` uses `0` for `RF_LINK_WIRED`, while `rf_slot_t` uses `0` for `RF_SLOT_24G`. Always convert via `rf_link_slot()`.

RX frames:

- `02 06 00 <leds> <slot> <state> <adc_lo> <adc_hi> <?> <ck>` (10 B): response to `0x06`. `frame[3] & 0x07` carries host HID Lock LEDs (Num/Caps/Scroll); `frame[4]` echoes active slot (`0x0A` wired, `0` 2.4 GHz, `1..3` BT); `frame[5]` carries link state (BT: `3` connected, `1` pairing, `2` reconnecting, `0` disconnected); `frame[6..7]` carries the 16-bit LE 10-bit battery ADC.
- `02 01 ... <ck>` and `02 02 ... <ck>` (6 B): link-select and key-report ACKs.
- `03 00 ... <ck>` (6 B): connection announcement (acknowledged with `0xF0`; bypasses battery gauge damping on next status update).

### Pacing, polling, battery, and USB teardown

- `rf_queue` holds 6 x 28 B slots (overwrite-oldest). Reports wait for `02 02` ACK with lost-frame healing so wireless taps are not dropped and held keys do not stick.
- `rf_tick()` polls `0x06` every `100 ms` (`250 x 400 us`), declares disconnect after `10` misses (`1.0 s`), and schedules a `+15..75 ms` follow-up poll after Lock key transitions so wireless Caps Lock updates immediately without extra idle traffic.
- When entering wireless mode, `usb_hw_deinit()` disables the USB transceiver (`USBCON &= ~0x80`) without clearing `interface0_protocol`, preserving NKRO over wireless. Returning to wired sends `0x0E` followed by `0x0B 0`, clears `IEN1` EUART0 enable, and reinitializes USB.
- Battery gauge converts the BK3632 10-bit ADC (`0%` below `715`, steps at `737 / 781 / 846 / 912`), slews `rf_batt_pct` via the 12-byte `CODE 0xAF8D` damping curve (`20, 10, 5, 2...`), caps at `99%` while charging (`P7.7` LOW), and snaps to `100%` at `>= 95%` when charging completes. `rf_charge_poll()` runs every 64th `rf_task()` pass.
- The BK3632 protocol has no pairing-erase command; re-pairing always uses `cmd 0x01` with `flag = 1`.

## Sleep and power management

`user_sleep_supported()` (`user_sleep.c`) tracks the slide switch live:

- Wired mode (`USER_SLEEP_USB`): enters power-down on USB bus suspend.
- Wireless modes (`USER_SLEEP_RF`): enters power-down after `21,000` sleep frames (`sleep_frame_div` = 32 x `200 us` = `6.4 ms/frame`, ~134 s inactivity).

`user_sleep_ready()` and `user_sleep_cancel()` let the `Esc`/`F1` fade-out pattern finish before `sleep_task()` flushes pending settings (`settings_flush()`) and pauses `Timer2` and PWM.

Wake and parking sequence (`user_sleep_prepare()`, verified on hardware for USB suspend and wireless inactivity; sleep current draw unmeasured):

1. `rf_sleep_prepare()` drains any in-flight EUART0 TX, emits stock radio sleep (`0x0C` with `tx[2]=8, tx[3]=7` followed by `0x0B 0` when `link_connected`, or `0x0B 1` when disconnected, gated on `P4.7`), drains again, and sets `IEN1 &= ~_ES0` and `SCON = 0`.
2. All 6 rows (`P7.0..3`, `P5.3..4`) become inputs with pull-ups; all 15 columns and `P4.5/6`, `P7.4`, `P0.5/6/7` are driven LOW before switching to output direction.
3. Off-matrix parking sets `P0.0/1`, `P0.5/6`, `P7.4/7`, and `P4.5` to output LOW without pull-ups, `P0.7 = 1`, and `P7.6 = 0`.
4. `extint_wake_arm()` clears `EXF1`, sets `IENC = 0xF3`, `EXF0 = 0x40`, `IEN0 |= 0x02` (`EX4`), and enters `PCON |= 0x02`.
5. `user_sleep_wake()` must call `user_gpio_init()` before `rf_sleep_wake()`, restoring `P7.4` and `P4.5` to pull-up inputs before sampling the mode switch, reinitializing EUART0, pulsing `P0.2` LOW for `20 ms` to wake the BK3632 (stock `0x7E88-0x7E95`), and re-enabling `_ES0`.

## Firmware architecture, options, and memory budget

Interrupt priorities on SH68F90A:

| Priority | Source | Reason |
| --- | --- | --- |
| 3 (highest) | `_INT_EUART0` (`_ES0`) | No SBUF FIFO (`38.3 us/byte` at `260,870 baud`) |
| 2 | `_INT_PWM0` (`_EPWM0`) | Parks all 3 PWM banks within the `15 us` `0..DUTY1` dead-time window |
| 1 | `_INT_USB` (`_EUSB`) | Prevents `Timer2` from delaying EP0 `SETUP` + `DATA OUT` LED reports |
| 0 | `Timer2` (`_ET2`) | `200 us` interleaved column scan + tick |

Build options (`meson.options`):

- `-Dautotype=false`: disables `Fn+Space` / `Fn+Encoder` anti-idle macro (`aula_macro.c`). When enabled, `aula_macro` waits for full matrix release (because `MO()` keys bypass `kb_process_record()` and release clears the report), enforces a 5 s stuck-key timeout, sends an asynchronous `MACRO_FLUSH` Backspace on cancel, and calls `sleep_note_activity()`.
- `-Drf_diag=false`: disables the `Fn+R` wireless diagnostic LED overlay on `1`-`0`.
- `-Drgb_default_off=true`: boots with lighting off after settings reset.
- `-Dfn_row_media=true`: places media/brightness keys on the unshifted F-row.

Reused `user_settings` fields (avoids changing the shared `nvm.c` struct length):

| `user_settings` field | AULA F75 role |
| --- | --- |
| `ul_effect` | Color mode (`0-6` palette, `7` wheel, `8` VialRGB custom) |
| `ul_brightness` | RGB scroll direction |
| `battery_indicator_on` | `IND_STATUS` (`Esc`/`F1` LED enable) |
| `led_color` | `IND_CAPS` (Caps Lock LED enable) |
| `ul_speed` | `IND_CHARGE` (charging / low-battery indicator enable) |
| `rf_link` | Saved Bluetooth slot (`1-3`) |

Release Vial memory budget (`-Dvia=enabled -Dvial=enabled --buildtype=release -Dautotype=false -Drf_diag=false`):

- Flash: `56,200 / 58,368 B` (`2,168 B` free); remaining 6 KB holds 4 x 512 B dynamic/Vial store (`0xE400-0xEBFF`), 512 B `user_settings` (`0xEC00-0xEDFF`), 512 B trampoline marker (`0xEE00-0xEFFF`), and 4 KB factory bootloader (`0xF000-0xFFFF`).
- XRAM: `3,792 / 4,096 B` (`304 B` free).
- Internal RAM: stack starts at `0x27` (`217 B` available).

Debug builds (`--buildtype=debug`) stream `dprintf` output over HID vendor page `0xFF31`, usage `0x74`, Report ID 7 (`src/smk/usb.c` includes the `FEATURE` item required by Windows HID validation). Read logs with `tools/smk-console`.

## Bootloader and JTAG recovery

The factory ISP bootloader (`0xF000-0xFFFF`) owns reset (`0x0000: LJMP 0xF000`):

- At power-on, it checks `0xEFFB` for `0x02` (`LJMP` opcode to the application entry). If missing (such as after an interrupted flash), it stays in USB ISP mode (`0603:1020`).
- Software ISP entry (`0xFF00`) checks `A == 0x5A` and `B == 0xA5` and re-enters USB ISP (`src/platform/sh68f90/isp.c`).

| Failure mode | Recovery |
| --- | --- |
| Firmware running and enumerates | Run `sinowisp write` normally (`isp_jump()` enters `0xFF00`) |
| Incomplete flash, enumerates as `0603:1020` | Bootloader is already waiting; run `sinowisp write` |
| Firmware hangs before USB starts or corrupts `0x0000`/`0xEFFB` | Hardware JTAG recovery via `sinodude` |

Hardware JTAG recovery has been verified on a physical AULA F75 using an ESP32-S3 (`ESP32-S3-Zero`) running `sinodude` at native 3.3 V CMOS (no external resistors or Zener diodes required):

- `GPIO4 -> TCK`, `GPIO5 -> TMS`, `GPIO6 -> TDI`, `GPIO7 -> TDO`, `GND -> GND` on the `J2` header below `U1` (`VDD`, `TCK`, `TDI`, `TMS`, `TDO`, `GND`).
- The ESP32-S3 CDC-ACM port (`115200 8N1`, `VID_16C0&PID_05DF`) handles the 3-step `calibration()` timing window while the keyboard is power-cycled.
- Flash a full image (`aula-f75_default_full.hex`, containing firmware + bootloader + reset/trampoline vectors):

```sh
avrdude -C avrdude.conf -c sinodude -p sh68f90a -P COM7 -U flash:w:aula-f75_default_full.hex:i
```

![AULA F75 PCB showing U1 (SH68F90A / J2) and U5 (BK3632 / J3, P00, P01)](../images/aula-f75-pcb-ics.jpg)

PCB silkscreen (`...-2635-916-3632-V02`, `1.2MM 02.01.02.590A`, `SOAI 2023.10.11`):

- Left: `U1` (LQFP64 SinoWealth SH68F90A / `BYK916`) with 6-pin ICP/JTAG header `J2` below it (`VDD`, `TCK`, `TDI`, `TMS`, `TDO`, `GND`).
- Right: `U5` (SOP16 Beken BK3632 wireless SoC, paired with `Y1` `16.000 MHz` crystal and `ANT` matching network) with 6-pin SPI/JTAG header `J3` (`GND`, `CSN`, `MISO`, `MOSI`, `CLK`, `VCC`) and UART download test pads `P00` and `P01` directly below `U5`.
