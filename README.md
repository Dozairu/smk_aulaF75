# Vial for the AULA F75, on SMK

Open-source firmware for the original Epomaker x AULA F75 (SinoWealth SH68F90A / BYK916) with Vial support. You can remap keys, configure tap-hold, tap dance, combos, key overrides, and lighting on [vial.rocks](https://vial.rocks) in a Chromium-based browser on Linux, macOS, and Windows without loading a JSON definition file.

![The AULA F75 in Vial (vial.rocks)](docs/images/vial-keymap.png)

This repository ([Dozairu/smk_aulaF75](https://github.com/Dozairu/smk_aulaF75)) is a downstream fork of [SMK](https://github.com/karstx/smk) and [Thaolia/smk_aulaF75](https://github.com/Thaolia/smk_aulaF75), with Vial protocol support and a QMK-style action engine ported from [mathaimp/aula-f75-vial](https://github.com/mathaimp/aula-f75-vial). See [Credits](#credits).

This firmware is for the classic SH68F90A AULA F75 only. It does not support the AULA F75 Ultra (`FFFE:00A9`, ARM WB32FQ95).

## What it adds

- Vial protocol 6 with VialRGB: self-hosted compressed definition, Esc + Enter unlock, 4 layers, rotary encoder, macros, and matrix tester.
- QMK-style action engine ([`src/smk/action.c`](src/smk/action.c), host-tested): `MO`, `TG`, `TO`, `DF`, `TT`, `LM`, `OSL`, `MT`/`LT` tap-hold options (tapping term, permissive hold, hold on other key press, retro tapping, quick tap), one-shot mods and layers, and modded keycodes.
- 8 tap dances, 8 combos, 4 key overrides, QMK settings (tap-hold, combo term, one-shot keys, Grave Escape, Magic), and quantum keycodes (`QK_BOOT`, `EE_CLR`, Caps Word, Repeat / Alt Repeat, Layer Lock, tri-layer, Space Cadet, lighting keys).
- Onboard Aula RGB effects plus per-key direct RGB streaming from SignalRGB (`0xF0`/`0xF1`) and OpenRGB (VialRGB Direct Mode, 80 physical keys) at a 333.3 Hz PWM refresh rate.
- Wireless fixes for 2.4 GHz and Bluetooth: reports pace on the radio module's ACK and heal lost frames to prevent dropped taps and stuck repeats.
- Hold `Fn+B` to show battery charge on keys `1` through `0` (green above 50%, orange up to 50%, red up to 20%).
- Mode-switch color sweep: red for wired, green for 2.4 GHz, blue for Bluetooth.
- Clearer `Esc`/`F1` charging, full, and low-battery indicator patterns, settings-preserving flashes (`--keep` / `*_flash_keep`), `-Drgb_default_off`, `-Dfn_row_media`, and indicator toggle keys.

For Vial details, settings, effect names, storage layout, and memory budget, see [docs/vial.md](docs/vial.md). For pinout, RGB, wireless protocol, sleep, and recovery details, see [docs/keyboards/aula-f75.md](docs/keyboards/aula-f75.md).

## Before you flash

Flashing replaces your keyboard's firmware. Back up the stock firmware first and store that copy outside this repository, because the stock firmware is closed-source and is your only way back to factory behavior.

Do not unplug the cable during a flash, do not flash an image built for another keyboard, and do not flash on battery. Connect the USB cable and set the mode switch to wired. This firmware has only been tested on the author's own unit; other hardware revisions may differ, so you flash at your own risk.

## Flash a release (no building)

On Windows, you can download `aula-f75-flasher-<version>-windows-x64.exe` from the [latest release](https://github.com/Dozairu/smk_aulaF75/releases/latest). It bundles `sinowisp` and the recommended firmware with no Python needed, saves backups in the same folder as the `.exe`, and guides you through backing up stock firmware before flashing. Close AULA F75 software, OpenRGB, SignalRGB, and Vial/VIA browser tabs before typing `CONFIRM`.

On Linux, macOS, or Windows with Python 3.9+, [`tools/flash.py`](tools/flash.py) (standard library only) downloads the latest release and `sinowisp`, verifies `SHA256SUMS`, prompts before writing, and flashes the keyboard.

Download the script:

```sh
curl -LO https://raw.githubusercontent.com/Dozairu/smk_aulaF75/aulaF75/tools/flash.py
# or: wget https://raw.githubusercontent.com/Dozairu/smk_aulaF75/aulaF75/tools/flash.py
```

On Windows PowerShell:

```powershell
curl.exe -LO https://raw.githubusercontent.com/Dozairu/smk_aulaF75/aulaF75/tools/flash.py
```

Connect the USB cable, set the mode switch to wired, and run:

```sh
python3 flash.py --backup-only   # First time only, on stock firmware. Saves to ./f75_backup/
python3 flash.py                 # Flash latest release (resets keymap and settings)
python3 flash.py --keep          # Flash latest release and keep your keymap and settings
python3 flash.py --dry-run       # Download and verify without touching the keyboard
```

Pass `--full` for the image that includes `Fn+Space` auto-type and `Fn+R` radio diagnostics. On Linux, run with `sudo` unless you installed the [udev rules](#linux-permissions). On Windows, run `py flash.py ...` (the script was tested primarily on Linux, so test with `--dry-run` first).

Once flashed, open [vial.rocks](https://vial.rocks) in a Chromium-based browser. The keyboard appears as "AULA F75".

Note on RGB software: if OpenRGB or another RGB app is actively controlling the keyboard, Vial will time out until you turn off the RGB software first ("Lights Off" in OpenRGB is sufficient).

If a release changes the storage layout version, `--keep` cannot migrate your saved data and the keyboard boots with defaults. Export your layout in Vial first (`File -> Save current layout`).

## Backup, going back to stock, and recovery

These steps use `sinowisp` (cached by `flash.py` in `~/.aula-f75-vial/sinowisp-*/`, or downloaded from the [sinowisp releases page](https://github.com/karstx/sinowisp/releases/latest)).

Manual backup:

```sh
sudo sinowisp read -d aula-f75 -s full     --format bin f75_stock_full.bin
sudo sinowisp read -d aula-f75 -s firmware --format bin f75_stock_firmware.bin
sha256sum f75_stock_*.bin > SHA256SUMS
```

Restore stock firmware (always write the 61,440-byte `firmware` file, never the `full` file, because `sinowisp` cannot write the bootloader region and rejects it with "Length Mismatch"):

```sh
sudo sinowisp write -d aula-f75 --format bin --reboot true --force f75_stock_firmware.bin
```

`sinowisp` flashes the application (`0x0000-0xEFFF`) through the keyboard's factory ISP bootloader (`0xF000-0xFFFF`), which it leaves untouched. As long as that bootloader can be reached, you can always reflash over USB.

| Symptom | Recovery path |
| --- | --- |
| Keyboard works normally over USB | Flash again normally; `sinowisp` asks the running firmware to jump to ISP. |
| Interrupted flash, shows up as `0603:1020` over USB | Bootloader is waiting in ISP mode. Run `sinowisp write` again. |
| Nothing over USB (hangs before USB starts) | Hardware JTAG recovery with [sinodude](https://github.com/karstx/sinodude), verified on this board with an ESP32-S3. See [Bootloader and JTAG recovery](docs/keyboards/aula-f75.md#bootloader-and-jtag-recovery). |

## Flash manually (without `flash.py`)

1. Back up the stock firmware first using the commands above.
2. Download `aula-f75-vial-<version>.hex` (recommended) or `aula-f75-vial-<version>-full.hex` and `SHA256SUMS` from the [latest release](https://github.com/Dozairu/smk_aulaF75/releases/latest), and verify the checksum (`sha256sum`, `shasum -a 256`, or `certutil -hashfile <file> SHA256`).
3. With the USB cable connected and the switch on wired, run a clean flash (add `sudo` on Linux if needed):

   ```sh
   sinowisp write -d aula-f75 --reboot true --force aula-f75-vial-v0.1.0.hex
   ```

   To keep your existing keymap and settings, download [`utils/flash_keep.py`](utils/flash_keep.py) next to the `.hex` and run:

   ```sh
   python3 -I flash_keep.py --sinowisp ./sinowisp --device aula-f75 --keep 58368 60928 aula-f75-vial-v0.1.0.hex
   ```

4. Open Vial (`File -> Load` if restoring a saved layout).

## Build from source

The toolchain (SDCC, Meson, `sinowisp`, patched `ucsim-sh68f90`) is provided by [Nix](https://nixos.org/) with flakes enabled:

```sh
git clone -b aulaF75 https://github.com/Dozairu/smk_aulaF75.git
cd smk_aulaF75
nix develop
```

Configure and compile (disabling `autotype` and `rf_diag` keeps `2,168 B` of flash free):

```sh
meson setup build-vial -Dvia=enabled -Dvial=enabled --buildtype=release \
      -Dautotype=false -Drf_diag=false
meson compile -C build-vial aula-f75_default_smk.hex
```

Flash over USB with the switch on wired:

```sh
meson compile -C build-vial aula-f75_default_flash        # clean flash (resets settings)
meson compile -C build-vial aula-f75_default_flash_keep   # keeps keymap and settings
```

## Linux permissions

Vial needs read/write access to `hidraw`, and `sinowisp` needs access to the raw USB device in both normal mode (`258a:010c`) and bootloader mode (`0603:1020`). Install [`utils/70-aula-f75-vial.rules`](utils/70-aula-f75-vial.rules), then unplug and replug the keyboard:

```sh
sudo cp utils/70-aula-f75-vial.rules /etc/udev/rules.d/
sudo udevadm control --reload && sudo udevadm trigger
```

On NixOS:

```nix
services.udev.extraRules = ''
  KERNEL=="hidraw*", ATTRS{idVendor}=="258a", ATTRS{idProduct}=="010c", MODE="0660", GROUP="users"
  KERNEL=="hidraw*", ATTRS{idVendor}=="0603", ATTRS{idProduct}=="1020", MODE="0660", GROUP="users"
  SUBSYSTEM=="usb", ATTR{idVendor}=="258a", ATTR{idProduct}=="010c", MODE="0660", GROUP="users"
  SUBSYSTEM=="usb", ATTR{idVendor}=="0603", ATTR{idProduct}=="1020", MODE="0660", GROUP="users"
'';
```

## Wireless quick reference

The physical slide switch selects Wired USB, 2.4 GHz, or Bluetooth. In Bluetooth mode, `Fn+1`, `Fn+2`, and `Fn+3` select slots 1-3. Pressing the already-active slot (or `Fn+` `` ` ``) starts pairing; the board advertises as `AULA-F75 5.0 KB`.

## Programming tools

| Tool | Hardware | Interface | Notes |
| --- | --- | --- | --- |
| [sinowisp](https://github.com/karstx/sinowisp) | USB cable only | ISP | Writes the application through the ISP bootloader (`*_flash`, `*_flash_keep`). Cannot write the bootloader region. |
| [sinodude](https://github.com/karstx/sinodude) + [sinodude-serial](https://github.com/karstx/sinodude/tree/main/firmware) | Arduino Nano or ESP32-S3 | ICP / JTAG | Reads and writes full flash including bootloader (`*_full_flash`). Hardware recovery path. |
| [sinodude](https://github.com/karstx/sinodude) + SinoLink | SinoLink dongle | ICP | Full flash write through SinoLink (`-Dicp_programmer=sinolink`). |
| ProWriter + SinoLink | SinoLink dongle | ICP | SinoWealth Windows programmer; writes `<board>_<layout>_full.hex`. |

SMK also includes [its own ISP bootloader](docs/bootloader.md) (`S + M + K` cold-boot chord), which requires ICP/JTAG to install. The standard AULA F75 flow keeps the factory bootloader instead.

## Development

```sh
meson setup build
meson compile -C build aula-f75_default_smk.hex aula-f75_boot.hex
meson test -C build sim-tests --print-errorlogs
SMK_FIRMWARE="$PWD/build-vial/aula-f75_default_smk.hex" SMK_BOOTLOADER="$PWD/build-vial/aula-f75_boot.hex" meson test -C build-vial sim-tests --print-errorlogs
meson test -C build-vial action --print-errorlogs
```

- Build options (`meson configure`): `via`, `vial`, `nkro`, `sleep`, `rgb_default_off`, `fn_row_media`, `autotype`, `rf_diag`. See [`meson.options`](meson.options).
- Protocol probe: [`tools/vial_probe.py`](tools/vial_probe.py) inspects the Vial protocol over `hidraw` (read-only).
- Debug console: debug builds (`--buildtype=debug`) stream `dprintf` output over HID; read it with [`tools/smk-console`](tools/smk-console): `cargo run --release --manifest-path tools/smk-console/Cargo.toml -- 258a:010c`.

Further reading: [VIA](docs/via.md), [Vial](docs/vial.md), [Vial roadmap](docs/vial-roadmap.md), [AULA F75 hardware & firmware](docs/keyboards/aula-f75.md), [AULA F75 stock firmware RE](docs/keyboards/aula-f75-stock-re.md), [ISP bootloader](docs/bootloader.md), and platforms ([SH68F90](docs/platforms/sh68f90.md), [SH68F881](docs/platforms/sh68f881.md), [SH68F89](docs/platforms/sh68f89.md)).

## Credits

- [SMK](https://github.com/karstx/smk) by Karolis Stasaitis ([karstx](https://github.com/karstx)) and contributors: SinoWealth 8051 platform, USB stack, ISP bootloader, build system, simulator tests, `sinowisp`, and `sinodude`. VIA / dynamic keymap support was started by aierm. [SMK Discord](https://discord.gg/SZFBDBuxrK).
- [aula-f75-vial](https://github.com/mathaimp/aula-f75-vial) by Mathai Mathew ([mathaimp](https://github.com/mathaimp)): Vial protocol 6, VialRGB, QMK-style `action.c` key engine and host tests, wireless ACK pacing and frame healing, `flash_keep`, `tools/flash.py`, `Fn+B` battery bar, and transport-colored mode-switch wipe.
- [smk_aulaF75](https://github.com/Thaolia/smk_aulaF75) by [Thaolia](https://github.com/Thaolia) (with commits from james and others): initial AULA F75 port reverse-engineered from stock firmware (EUART0 wireless, RGB engine and effects, encoder, battery, indicators).
- Vial and [QMK](https://qmk.fm/): protocol, configurator, and key behavior semantics.
