# AULA F75 Stock Firmware Reference

Disassembly and protocol reference from the original Epomaker x AULA F75 factory firmware (61,440 B application `0x0000-0xEFFF` + 4,096 B ISP bootloader `0xF000-0xFFFF`). For the SMK firmware architecture and hardware pinout, see [aula-f75.md](aula-f75.md).

## Stock flash and IAP map (`0xC600-0xEBFF`)

The stock firmware reserves 19 x 512 B pages (`9,728 B`, pages `99..117`) for IAP flash-emulated EEPROM (`fcn.0000AAC1` saves with `EA=0` and `fcn.0000EEE3` column release; `fcn.0000AEE4` enforces `99 <= page <= 117`; `fcn.0000989F` re-checks bounds before writing `IB_CON1..5`).

| Page(s) | Address range | Radio / USB cmd | Contents |
| --- | --- | --- | --- |
| 99 | `0xC600-0xC7FF` | `0x44` / `0x04`, `0x84` / `4` | 128 B settings block (`5A A5` validity marker at offset 126) |
| 100 | `0xC800-0xC9FF` | `0x49` / `0x09`, `0x8A` / `10` | Family A RGB palettes (`5A A5` at offset 506) |
| 101 | `0xCA00-0xCBFF` | `0x42` / `0x02`, `0x86` / `6` | Family B palettes (`0xCAA0+`), default colors (`0xCB7A`), 378 B per-key lighting |
| 102-103 | `0xCC00-0xCFFF` | `0x41` sub 0, `0x83` / `3` | Region 0: base remap table at `0xCE00` (`5A A5` at offset 510) |
| 104-105 | `0xD000-0xD3FF` | `0x41` sub 1, `0x83` / `3` | Region 1: factory Fn layer at `0xD000` (`5A A5` at offset 510) |
| 106-107 | `0xD400-0xD7FF` | `0x41` sub 2, `0x83` / `3` | Region 2 (`5A A5` at offset 510) |
| 108-109 | `0xD800-0xDBFF` | `0x41` sub 3, `0x83` / `3` | Region 3: remap profiles 0 (`0xD800`) and 1 (`0xDA00`) (`5A A5` at offset 510) |
| 110-117 | `0xDC00-0xEBFF` | `0x43` / `0x03`, `0x85` / `5` | Remap profiles 2-9 (8 x 512 B, blank in stock dump, no `5A A5`) |

## SH68F90A interrupt vector table

The SH68F90A vector spacing is 8 bytes starting at `0x0003`:

| Address | Vector | Stock handler | Peripheral |
| --- | --- | --- | --- |
| `0x0003` | 0 | `0xA4D7` | Timer2 (tick + RGB + `euart0_parse` call) |
| `0x000B` | 1 | `0xEF94` | INT4 (matrix wake) |
| `0x0013` | 2 | `0xEF9A` | INT3 |
| `0x001B` | 3 | `0xEFA0` | INT2 |
| `0x003B` | 7 | `0xAC60` | USB |
| `0x0043` | 8 | `0x72BA` | PWM0 (column advance + row read `0x73A6`) |
| `0x004B` | 9 | `0xEE12` | PWM1 |
| `0x0053` | 10 | `0xEE26` | PWM2 |
| `0x0063` | 12 | `0x816B` | PWM4 (systick counters + encoder poll `0x8284`) |
| `0x006B` | 13 | `0xA544` | EUART0 (radio UART) |

Vectors `0x23` (SCM), `0x2B` (LPD), `0x33` (SPI), `0x5B` (PWM3), and `0x7B` are unused in the stock image.

## Stock ROM lighting tables and engines

Contiguous ROM lighting block (`CODE 0x2922-0x3033`):

| Address | Size | Contents |
| --- | ---: | --- |
| `0x2922` | 18 B | Fixed `DUTY1` channel phases (`0xB4 + index`, indexed by `row * 3 + color`) |
| `0x2937` | 10 B | Brightness gain ramp: `00 08 10 18 20 28 32 3C 46 50` (scaled as `x * gain / 80` in `0xA0F0`) |
| `0x2941` | 24 B | 8 RGB triplets (7 fixed colors + black) |
| `0x2959` | 117 B | Concentric wave rings: 9 rings x 13 key IDs (`col * 8 + row`, `0xFF` empty, center `0x3A` at `(7,2)`) |
| `0x29CE` | 96 B | Breathing ramp: 48 steps `22 -> 255` and 48 steps `255 -> 22` |
| `0x2A2E` | 126 B | Shimmer (fx 6) phase field, rainbow mode 7 (`col * 6 + row`, 21 cols, values `1..191`) |
| `0x2AAC` | 126 B | Shimmer (fx 6) phase field, fixed modes 0-6 (`col * 6 + row`, 21 cols, values `0..95`) |
| `0x2B2A` | 576 B | Primary hue wheel: 192 x `(R,G,B)` triplets (only `0x7C12` reads `(B,G,R)`) |
| `0x2D6D` | 384 B | Secondary hue wheel: 128 x `(R,G,B)` triplets (used by Keywave `0x82A5`) |
| `0x2EED` | 126 B | Spatial column table (`row * 21 + col`): identity except row 4 permutes slot 12 |
| `0x2F6B` | 126 B | Identity row table (`row * 21 + col`) |
| `0x2FE9` | 75 B | Fifteen 5-byte period tables (in ms, indexed by speed `0..4`) |

Additional lighting ROM tables:

- `CODE 0xC500` (126 B, `col * 6 + row`): 21-column superset presence/spatial map (`spatial_col * 8 + row` or `0xFF`), exact inverse of `0x2EED`. F75 cols 0-14 have 6 holes (`(1,0)`, `(3,5)`, `(4,5)`, `(6,5)`, `(7,5)`, `(11,5)`).
- `CODE 0xC800`: 7 fixed `(R,G,B)` palette colors (`FF0000`, `00FF00`, `0000FF`, `FFFF00`, `FF00FF`, `00FFFF`, `FFFFFF`) indexed as `0xC800 + effect * 21 + color_mode * 3`; mode `7` selects the hue wheel.
- `CODE 0x9FEA` (126 B, `row * 21 + col`, values `1..127`): Keywave angular-sweep phase field, unpacked from Keil init table `0x9FDE` to `XRAM 0x0E49` and transposed by `0xACA3` into `XRAM 0x0017`.
- `CODE 0xCAFC` (126 B, `col * 6 + row`): Gaming mode mask (`0xFF` on Esc, A, W, S, D, Left, Up, Down, Right; `0x00` elsewhere; no color data).
- `CODE 0xA8A3` / `0xA8BC` / `0xA8D5`: per-effect upper bounds (color max 7/4, speed max 4, brightness max 9).

Stock RGB XRAM layout and effect table (`0x1B13`):

- `XRAM 0x0017` (126 B): per-key intensity (`0..31`) or phase (`col * 6 + row`).
- `XRAM 0x0428-0x05A1` (378 B): per-key base `(R,G,B)`, combined via `base * intensity >> 5` (`0x62E6`).
- `XRAM 0x0152-0x02CB` (378 B): output `(R,G,B)` framebuffer (`col * 18 + row * 3 + comp`).
- `XRAM 0x05A2+` (540 B for 15 cols): 16-bit big-endian `DUTY2` buffer (`(value << 2) + phase[row * 3 + color]`), loaded to `PWM20..25`, `PWM10..15`, `PWM03..05`, `PWM00..02` by `fcn @ 0x6E61`.
- Effect dispatch (`0x1AEA` -> `0x1B13`): `0` Off (`0xEE6A`), `1` Concentric Wave (`0x746A`), `2` H-Gradient (`0x7C12`), `3` Solid Cycle (`0x9DA4`), `4` 2-dir H-Ripple (`0x5BE9`), `5` Rain (`0x9B2B`), `6` Shimmer (`0x60C9`), `7` 4-dir Ripple (`0x5BE9`), `8` Twinkle (`0xAC1C`), `10` Snake (`0x8DDF`), `11` Per-col Gradient (`0x6C9B`), `12` Reactive (`0x64F1`), `13` Self-feeding Ripple (`0x5BE9`), `15` Keywave (`0x82A5`), `16` V-Rainbow (`0x9659`), `17` Concentric Ripple fixed radius 9 (`0x746A`), `0x20` Gaming (`0x95A4`), `0x26` transient mode-switch snake (`0x8DDF`, restores `XRAM 0x0E24`), `0x2D` transient silent state. Effects `9` and `14` are empty (`ret`).

## Stock 128-byte settings block (`0xC600` / `0x09BF` / `0x030D`)

Loaded from flash `0xC600` to staging `XRAM 0x09BF` (`0xA611`) and copied to live `XRAM 0x030D` (`0xA2BB`).

| Offset | Live XRAM | Dump (`0xC600`) | Role |
| --- | --- | --- | --- |
| `0` | `0x030D` | `0x00` | Active remap profile (`0xD800 + idx * 512`) |
| `5` | `0x0312` | `0x00` | `0` = per-effect RGB settings, nonzero = global RGB settings |
| `6` | `0x0313` | `0x04` | Global brightness (`0..9`) |
| `7` | `0x0314` | `0x04` | Global speed (`0..4`) |
| `8` | `0x0315` | `0x07` | Global color `[3:0]` and direction `[7]` (`bit 0x24.3`) |
| `9` | `0x0316` | `0x00` | Effect family selector (`0` = Family A from offset 10, nonzero = Family B from offset 11) |
| `10` | `0x0317` | `0x04` | Family A effect (`0..14`) |
| `11` | `0x0318` | `0x20` | Family B effect (`0x20+`) |
| `12` | `0x0319` | `0x01` | Bluetooth slot (`1..3`) |
| `14` | `0x031B` | `0x00` | Active transport (`0` = wired USB, `1` = 2.4 GHz, `2` = BT) |
| `22` | `0x0323` | `0x00` | Remap profile enable (`0` = use base `0xCE00`) |
| `26` | `0x0327` | `0x00` | Encoder mode (`0` = volume, nonzero = RGB brightness) |
| `56..85` | `0x0345 + 2*e` | pairs | Per-effect `(b0, b1)` for Family A `e = 0..14` |
| `126..127` | `0x038B..0x038C` | `5A A5` | Page validity marker |

Per-effect `(b0, b1)` bitfields:

- `b0[4:0]`: brightness (`0..9`, `XRAM 0x0D19`).
- `b0[7]`: scroll direction (`bit 0x24.3`).
- `b1[3:0]`: color mode (`0..6` palette, `7` wheel, `XRAM 0x011C`).
- `b1[6:4]`: speed (`0..4`, `XRAM 0x0D9D`).
- `b1[7]`: preserved on write, unread by firmware.

## Stock remap tables (`0xCE00`, `0xD000`), dispatchers, and mouse engine

Each key record in `0xCE00` (base) and `0xD000` (Fn) is 4 bytes `(b0, b1, b2, b3)` indexed by `col * 6 + row`:

- `b0` (`0x0D18`): report selector (`0x8845`): `0x00` keyboard, `0x01` mouse, `0x02` consumer (`[0x09BD]=b3, [0x09BE]=b2`, skips Report ID 2 at `0x09BC`), `0x03` radio TX queue, `0x04` raw 3-byte Report ID 3 (`0x08C0..0x08C2`), `0x07` shortcuts (`0x4136`, keyed by `b3`), `0x08` action class (`0xA68D`, keyed by `b1`), `0x09` 0-3 counter (`0x030E`), `0x0D` Fn layer hold (`c8 r5`).
- `b1` (`0x0D17`): action class (`0..9`), mouse action (`1..13`), or internal modifier mask in `0x08B2` (`0x01` LCtrl, `0x02` LShift, `0x04` LWin, `0x08` LAlt, `0x10` RCtrl, `0x20` RShift).
- `b2` (`0x0D16`): parameter (sub-action, consumer high byte, or mouse auto-repeat interval `b2 * 2`).
- `b3` (`0x0D15`): HID usage or shortcut ID (`0x00..0x1D`).

Stock jump tables (9 total):

- Inline `0x4E45` switch tables: `0x0856` (13 RX `0x08` opcodes), `0x1741` (19 RGB effect seeders), `0x4136` (17 shortcuts), `0x8845` (9 report selectors).
- `LJMP` tables (`jmp @a+dptr`): `0x0495` (8 USB EP0 write commands), `0x391C` (10 EUART0 `0x08` TX sequencer arms), `0x5817` (9 USB EP0 read commands), `0x7B25` (13 mouse auto-repeater handlers inside `0x7AAD`), `0x865E` (13 mouse actions).

Factory Fn layer highlights (`CODE 0xD000`):

- `Fn+Esc`: shortcut `0x04` (factory reset, 3 s hold)
- `Fn+` `` ` ``: shortcut `0x08` (re-enter 2.4 GHz pairing)
- `Fn+1/2/3`: shortcuts `0x05/0x06/0x07` (BT slots 1-3)
- `Fn+Q/W/E`: shortcuts `0x19/0x18/0x1A` (Android / Windows / Mac)
- `Fn+G/B`: shortcuts `0x0A/0x11` (`0x11` battery bar / charging)
- `Fn+F4`: class 8 (`0x91D3` restore default per-key colors)
- `Fn+U/I/O`: Print Screen / Scroll Lock / Pause
- `Fn+Del` / `Fn+End`: Insert / Home
- `Fn+Up/Down` and `Fn+F5/F6`: class 3 brightness (`+/-`)
- `Fn+Left/Right`: class 4 speed (`-/+`)

Mouse engine: Report ID 7 (`CODE 0x5F7D`, 8 bytes at `0x09B0..0x09B7`: buttons 1-5, 16-bit LE X/Y, 8-bit Wheel, 8-bit AC Pan). Actions `1..5` toggle button bits using `CODE 0xEF04`; `6..13` step AC Pan, Wheel, X, or Y by `+/-1`; `b2 >= 2` enables auto-repeat via `fcn.00007AAD`.

## Stock USB EP0 config, EUART0 `0x08` container, and battery gauge

USB EP0 config commands (Report ID 6, buffer `XRAM 0x1100` -> `IDATA 0x76+`, cmd `IDATA[0x77]`):

- WRITE (`0x0495`, keys `3..10` + `0xAA`): `3` remap regions `0..3` (`0xCC00..0xD800`), `4` settings (`0xC600`), `5` profiles 2-9 (`0xDC00+`), `6` per-key lighting (`0xCA00+`), `8` wired-mode bit clear, `10` palettes (`0xC800+`), `0xAA` echo.
- READ (`0x5817`, keys `0x82..0x8A`): `0x82` template (`0xB3E3`/`0xB3FC`), `0x83` remap `0xCC00..0xD800`, `0x84` settings `0xC600`, `0x85` profiles `0xDC00+`, `0x86` per-key `0xCA00+`, `0x87` 2-byte status (`[0]` battery %, `[1]` bit 0 not charging / bit 4 VBUS), `0x88` live color table `0x0152`, `0x89` arm EP0, `0x8A` palettes `0xC800`.

Complete stock EUART0 TX command table (`IDATA 0x33..`, header `0x01`, checksum `0x55 - sum`; `0x05`, `0x07`, `0x0A` are never sent):

| Cmd | Len | Trigger / Notes |
| --- | ---: | --- |
| `0x01` | 6 | `01 01 <flag> <slot> 00 <ck>` (`R7=flag`, `R5=slot`; `0` = 2.4 GHz, `1..3` = BT) |
| `0x02` | 30 | 28 B keyboard/NKRO queue slot (`0x46C2`) |
| `0x03` | 13 | 11 B consumer/mouse queue slot (`0x4730`) |
| `0x04` | 6 | Periodic status/flag (`0xB06A`) |
| `0x06` | 6 | Status poll (`0xED53`), every 100 sequencer idle passes; 3 misses release `P0.2` |
| `0x08` | 23 | Container (`0xB093`): `[35]=0x13`, `[36]=opcode`, `[37]=count`, `[38]=seq`, `[39]=(sub<<4)\|len`, 14 B data |
| `0x09` | 32 | BT names (`0xA376`) from `0xAF6D` (`"AULA-F75 3.0 KB "`) and `0xAF7D` (`"AULA-F75 5.0 KB "`) |
| `0x0B` | 6 | Wired switch cleanup / connected sleep (`0`), disconnected sleep (`1`) (`0xB0BC`, `0xEED1`, `0x7DA3`) |
| `0x0C` | 6 | Sleep prep (`0x7D9B` / `0xAE50`): wire order `tx[2]=8, tx[3]=7` when `[0x0E3B] != 0`, before `0x0B 0` |
| `0x0D` | 6 | Battery % (`0xB108`) |
| `0x0E` | 6 | Wired mode notification (`0xEC85`) |
| `0xF0` / `0xF1` | 6 | RX ACKs (`0xACE6`) |

RX `0x08` container dispatcher (`0x0856`, 22-byte frame with checksum over 21 bytes) and `0x3901` TX sequencer (`0x391C`):

- `0x01..0x04`, `0x09` write remap regions, Family B lighting (no flash write, triggers `0xAF99`), profiles 2-9, settings (`0xC600`), and palettes (`0xC800`).
- `0x05` / `0x06`: read template `CODE 0xB3DC` / trigger immediate factory reset.
- `0x41..0x44`, `0x49`, `0x4A`: read back remap regions (`36 x 14 = 504 B`, stops before `5A A5`; unbounded `seq >= 36` reaches odd pages like `0xCE00`), per-key lighting (`27 x 14 = 378 B`), profiles 2-9 (`37 x 14` blocks covering 512 B), settings (`10 x 14` covering 128 B), palettes (`35 x 14 = 490 B`), and 2-byte battery/charger status (`0x4A`, twin of USB `0x87`).

Stock battery gauge (`0x801F`, called every 6th `02 06` frame) and encoder (`0x7928`):

- `CODE 0xAF8D` damping table (12 bytes): hex `14 0A 05 02 02 02 02 02 02 02 02 02` (decimal `20, 10, 5, 2...` ticks per 1% slew, indexed by `|displayed - target| / 10`).
- Low-battery hysteresis (`fcn.00001DC3`): `< 737` (`0x02E1`) for 200 samples sets `0x2D.4` (USB cutoff / backlight off); `>= 912` (`0x0390`) for 100 samples clears it. Intermediate ADC thresholds are `781` and `846`.
- Rotary encoder (`0x7928`): 6-bit quadrature history `(P0 >> 5) & 3` matches `0x0B`/`0x34` vs `0x38`/`0x07`; settings offset `26` selects Volume vs RGB brightness.
- Factory reset (`0x870C`): restores `0xC600`, `0xCB7A`, and `0xB400+` keymaps, blinks Blue/Green/Red, clears `0x2C.5`, and sends zero EUART0 commands (no pairing-erase command exists).

## BK3632 wireless SoC and hardware probing notes

![AULA F75 PCB showing U1 (SH68F90A / J2) and U5 (BK3632 / J3, P00, P01)](../images/aula-f75-pcb-ics.jpg)

- The BK3632 firmware lives inside the BK3632 itself, not inside the SH68F90A flash (stock 8051 image has only 60 free bytes at `0xEFC3`, max 512 B block entropy `6.53`, and max EUART0 TX frame `32 B`).
- On the `...-2635-916-3632-V02` (`1.2MM 02.01.02.590A`, `SOAI 2023.10.11`) PCB, `U5` (right) is an SOP16 BK3632 paired with `Y1` (`16.000 MHz`) and the `ANT` matching network; SPI download/debug pads are broken out on `J3` (`GND`, `CSN`, `MISO`, `MOSI`, `CLK`, `VCC`) and BIM UART download pads are broken out on `P00` and `P01` directly below `U5`. `U1` (left) is the SH68F90A with its 6-pin ICP/JTAG header `J2` (`VDD`, `TCK`, `TDI`, `TMS`, `TDO`, `GND`).
- Exact BK3632 core/memory specs are unverified. Sibling references: BK3633 V0.9 datasheet lists 32-bit RISC <= 80 MHz, 80 KB RAM, 500 KB flash, BT 5.2 + 2.4 GHz; BK3432 SDK uses ARM9E-S at 60 MHz and BIM UART bootloader.
- BK3633 Table 4 lists download/debug multiplexing on `GPIOA[0..1]` (`DL_UART_TX` / `DL_UART_RX`, QFN32 pins 23 and 24) and `GPIOA[3..7]` (SPI/JTAG). Section 3.8 documents one-time NVM (eFUSE) per-unit flash encryption and permanent, irreversible disabling of download and debug interfaces. Whether Aula locked the F75's BK3632 is untested.
- Why BYK916 reference SPI-ICP wiring does not apply: `fcn.0000EFA6` clears `SPCON` and `SPSTA` at boot, and SPI pins `P7.1..P7.4` are occupied by matrix rows 1-3 and the mode switch.
- Sniffing EUART0: tap `P5.5` (TXD), `P5.6` (RXD), `GND`, and optionally `P0.2` with a 3.3 V receive-only FTDI USB-TTL adapter (`260,870 baud` = `3,000,000 / 11.5`, 0% error; CH340 adapters are unreliable at non-standard rates).
- Unverified BK3632 dump avenues: BIM UART probe sends `01 E0 FC 01 00` (`LINK_CHECK`) at `115200 8E1` on `GPIOA[0..1]` during reset; BK7231-style SPI entry (`0xD2` stream at 30 kHz during reset) is unconfirmed on BK3632.
