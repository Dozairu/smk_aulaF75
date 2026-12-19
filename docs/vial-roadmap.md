# Vial on SMK Roadmap

Optional additions and hardening items for the Vial firmware. For current feature status, see [vial.md](vial.md).

## Budget (AULA F75 Vial release, `-Dautotype=false -Drf_diag=false`)

| Resource | Used | Free |
| --- | --- | --- |
| Code flash | `56,074 / 58,368 B` | `2,294 B` |
| XRAM | `3,792 / 4,096 B` | `304 B` |
| Saved-data store | `1,784 / 2,016 B` (4 x 512 B at `0xE400`) | `232 B` |

Code sizes below are estimates from SDCC listings of comparable functions.

## Features that fit

| Feature | Est. code | Resets Vial store once? | Notes |
| --- | --- | --- | --- |
| Auto Shift | ~0.85 KB | No (settings bytes 14-15, 17 are free) | QSIDs 3 and 4 in QMK Settings, `KC_AS*` keycodes. An earlier prototype was dropped before `588dc41` and needs rewriting. |
| Key override late activations | ~0.2 KB | No | Activate when a required mod is pressed or negative mod is released while trigger is held; mods-only triggers. |
| Vial Alt Repeat table | ~1.3-1.5 KB | Yes (new store area, 8 x 6 B) | Unhides Repeat / Alt Repeat in Vial's key picker. |
| 5th layer | Small | Yes | Uses 192 B XRAM (of 304 B free) and 192 B of store. |

Combinations that fit in `2,294 B`: Auto Shift + key override extras (~1.05 KB) or Alt Repeat table + key override extras (~1.6 KB). Auto Shift + Alt Repeat (~2.25 KB) needs extra room.

## Ways to free more room

- Shrinking the store from 4 sectors to 3 (reducing the VIA macro buffer from 768 B to 480 B, still 16 macros) frees 512 B of code and 288 B of XRAM, with a one-time storage version reset. Incompatible with adding a 5th layer.
- Already done: optional `autotype` and `rf_diag` flags (`bee3cc1`), dropping the VIA custom lighting menu under VialRGB (`8acef1c`), flat keymap reset and table-driven Magic (`f6e9fb2`), dead-code and ISR XRAM pruning (`-1,609 B` code, `-18 B` XRAM), shrinking EP0 `scratch` (`384 B` XRAM), and sharing SignalRGB's `direct_rgb` buffer for OpenRGB VialRGB direct mode.
- Rejected options: `--opt-code-size` (no code size improvement), removing `--stack-auto` from `action.c` (~200 B saved with reentrancy ABI risk), or simplifying flash save/load (breaks power-loss atomicity).

## Bugs and hardening

- Stale raw HID reply: an unread request leaves the next host tool one reply behind. Needs a hardware test to see if firmware can withdraw a queued EP2 IN packet on the SH68F90 (clearing `IEP2RDY`). Current workaround is replugging.
- Wireless pacing telemetry: count ACK timeouts (via `Fn+R` in a `-Drf_diag=true` build) to measure worst-case wait times in practice.

## Other ideas

- Simulator latency measurement: measure key-down to EP1 report latency in uCsim.
- Faster matrix scan: not planned; full scan already runs at `333.3 Hz` (`3.0 ms`, `0 ms` eager press) locked to LED PWM timing.
- Upstreaming: contribute the Vial layer back to upstream SMK or the AULA F75 port once settled.
