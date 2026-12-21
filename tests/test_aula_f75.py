#!/usr/bin/env python3
"""AULA F75 hardware, shortcut, and Vial/VialRGB/SignalRGB simulator tests.

Runs when SMK_FIRMWARE points to (or build/ resolves to) an aula-f75 image;
skips cleanly when testing other boards such as nuphy-air60.
"""

import unittest

from devices import BoardSim, SLED_BASE
from sim import DESC_STRING, Sim, get_descriptor

SIM = Sim()

# AULA F75 matrix coordinates (col, row) from src/keyboards/aula-f75/layouts/default/layout.c
FN_KEY = (8, 5)
DEL_KEY = (14, 1)
LWIN_KEY = (1, 5)
LALT_KEY = (2, 5)
W_KEY = (2, 2)
E_KEY = (3, 2)
T_KEY = (5, 2)

KC_INS = 0x49
KC_UP = 0x52
MOD_LALT = 0x04
MOD_LGUI = 0x08

VIAL_UID = [0x83, 0xF6, 0xF3, 0xC6, 0xDB, 0xD7, 0x5A, 0x01]


def setUpModule():
    reason = SIM.available()
    if reason:
        raise unittest.SkipTest(reason)
    if SIM.board != "aula-f75":
        raise unittest.SkipTest(f"AULA F75 tests skipped for board {SIM.board}")


def decode_usb_string(desc):
    return bytes(desc[2:]).decode("utf-16-le")


class TestAulaF75Identity(unittest.TestCase):
    def test_usb_strings_match_aula_f75(self):
        mfg = decode_usb_string(SIM.reassemble(SIM.control_in(get_descriptor(DESC_STRING, index=1, length=255))))
        prod = decode_usb_string(SIM.reassemble(SIM.control_in(get_descriptor(DESC_STRING, index=2, length=255))))
        self.assertEqual(mfg, "SMK")
        self.assertEqual(prod, "AULA F75")
        if SIM.has_vial:
            ser = decode_usb_string(SIM.reassemble(SIM.control_in(get_descriptor(DESC_STRING, index=3, length=255))))
            self.assertEqual(ser, "vial:f64c2b3c")

    def test_via_two_byte_led_report(self):
        if not SIM.has_via:
            self.skipTest("2-byte EP0 LED report path requires VIA_ENABLE")
        self.assertEqual(SIM.led_report(0x05, length=2, report_id=0x03), 0x05)


class TestAulaF75Shortcuts(unittest.TestCase):
    def _tap_fn_combo(self, kb, key):
        kb.matrix.press(*FN_KEY)
        kb.scan_steps(45)
        kb.matrix.press(*key)
        kb.scan_steps(45)
        kb.matrix.release(*key)
        kb.matrix.release(*FN_KEY)
        kb.scan_steps(180)

    def test_fn_del_sends_insert(self):
        kb = BoardSim()
        try:
            kb.boot(usb=True)
            kb.mark_usb_configured()
            kb.matrix.press(*FN_KEY)
            kb.scan_steps(45)
            before = len(kb.ep1_keyboard_reports())
            kb.matrix.press(*DEL_KEY)
            kb.scan_for_report(max_hits=80)
            reps = kb.ep1_keyboard_reports()[before:]
        finally:
            kb.close()
        self.assertTrue(any(r[2] == KC_INS for r in reps), f"expected KC_INS (0x49); got {reps}")

    def test_win_lock_blocks_lgui_until_toggled_off(self):
        kb = BoardSim()
        try:
            kb.boot(usb=True)
            kb.mark_usb_configured()
            self._tap_fn_combo(kb, LWIN_KEY)

            before_locked = len(kb.ep1_keyboard_reports())
            kb.matrix.press(*LWIN_KEY)
            reps_locked = kb.scan_steps(45)[before_locked:]
            kb.matrix.release(*LWIN_KEY)
            kb.scan_steps(180)

            self._tap_fn_combo(kb, LWIN_KEY)
            before_unlocked = len(kb.ep1_keyboard_reports())
            kb.matrix.press(*LWIN_KEY)
            kb.scan_for_report(max_hits=80)
            reps_unlocked = kb.ep1_keyboard_reports()[before_unlocked:]
        finally:
            kb.close()
        self.assertFalse(any(r[0] & MOD_LGUI for r in reps_locked),
                         f"WIN_LOCK must suppress LGUI; got {reps_locked}")
        self.assertTrue(any(r[0] & MOD_LGUI for r in reps_unlocked),
                        f"toggling WIN_LOCK off must restore LGUI; got {reps_unlocked}")

    def test_wasd_swap_remaps_w_to_up(self):
        kb = BoardSim()
        try:
            kb.boot(usb=True)
            kb.mark_usb_configured()
            self._tap_fn_combo(kb, T_KEY)

            before = len(kb.ep1_keyboard_reports())
            kb.matrix.press(*W_KEY)
            kb.scan_for_report(max_hits=80)
            reps = kb.ep1_keyboard_reports()[before:]
        finally:
            kb.close()
        self.assertTrue(any(r[2] == KC_UP for r in reps), f"WASD_SWAP must map W to KC_UP; got {reps}")

    def test_os_mac_swaps_lalt_and_lgui(self):
        kb = BoardSim()
        try:
            kb.boot(usb=True)
            kb.mark_usb_configured()
            self._tap_fn_combo(kb, E_KEY)

            before_alt = len(kb.ep1_keyboard_reports())
            kb.matrix.press(*LALT_KEY)
            kb.scan_for_report(max_hits=80)
            reps_alt = kb.ep1_keyboard_reports()[before_alt:]
            kb.matrix.release(*LALT_KEY)
            kb.scan_steps(180)

            before_gui = len(kb.ep1_keyboard_reports())
            kb.matrix.press(*LWIN_KEY)
            kb.scan_for_report(max_hits=80)
            reps_gui = kb.ep1_keyboard_reports()[before_gui:]
        finally:
            kb.close()
        self.assertTrue(any(r[0] & MOD_LGUI for r in reps_alt),
                        f"Mac mode must map LAlt to LGUI; got {reps_alt}")
        self.assertTrue(any(r[0] & MOD_LALT for r in reps_gui),
                        f"Mac mode must map LWin to LAlt; got {reps_gui}")


class TestAulaF75VialProtocol(unittest.TestCase):
    def setUp(self):
        if not SIM.has_vial:
            self.skipTest("Vial protocol tests require a -Dvial=enabled build")

    def test_vial_identity_unlock_and_entries(self):
        kb = BoardSim()
        try:
            kb.boot(usb=True)
            kb.mark_usb_configured()

            via_ver = kb.raw_hid_exchange([0x01])
            layers = kb.raw_hid_exchange([0x11])
            vial_id = kb.raw_hid_exchange([0xFE, 0x00])
            def_size = kb.raw_hid_exchange([0xFE, 0x01])
            unlock = kb.raw_hid_exchange([0xFE, 0x05])
            entries = kb.raw_hid_exchange([0xFE, 0x0D, 0x00])
        finally:
            kb.close()

        self.assertEqual(via_ver[1:3], [0x00, 0x09])
        self.assertEqual(layers[1], 4)
        self.assertEqual(vial_id[0:4], [6, 0, 0, 0])
        self.assertEqual(vial_id[4:12], VIAL_UID)
        self.assertEqual(vial_id[12], 1)

        size = def_size[0] | (def_size[1] << 8) | (def_size[2] << 16) | (def_size[3] << 24)
        self.assertGreater(size, 0)

        self.assertEqual(unlock[0], 0)
        self.assertEqual(unlock[1], 0)
        self.assertEqual(unlock[2:6], [0, 0, 3, 13])
        self.assertEqual(unlock[6], 0xFF)

        self.assertEqual(entries[0:3], [8, 8, 4])
        self.assertEqual(entries[31], 0x03)

    def test_vial_qk_boot_firewall_when_locked(self):
        kb = BoardSim()
        try:
            kb.boot(usb=True)
            kb.mark_usb_configured()

            kb.raw_hid_exchange([0x05, 0, 3, 1, 0x7C, 0x00])
            got = kb.raw_hid_exchange([0x04, 0, 3, 1])

            kb.raw_hid_exchange([0x0B])
            out = kb.call_void("usb_task")
        finally:
            kb.close()

        self.assertEqual(got[4:6], [0x00, 0x00], f"locked Vial must strip QK_BOOT; got {got[4:6]}")
        self.assertEqual(kb.stopped_at(out), SLED_BASE,
                         f"locked VIA bootloader jump must not jump to ISP; out:\n{out}")

    def test_vialrgb_80_leds_direct_mode_and_signalrgb(self):
        kb = BoardSim()
        try:
            kb.boot(usb=True)
            kb.mark_usb_configured()

            info = kb.raw_hid_exchange([0x08, 0x40])
            num_leds = kb.raw_hid_exchange([0x08, 0x43])
            led0 = kb.raw_hid_exchange([0x08, 0x44, 0, 0])
            led79 = kb.raw_hid_exchange([0x08, 0x44, 79, 0])
            led80 = kb.raw_hid_exchange([0x08, 0x44, 80, 0])

            kb.raw_hid_exchange([0x07, 0x41, 1, 0, 128, 0, 255, 255])
            mode = kb.raw_hid_exchange([0x08, 0x41])
            fastset = kb.raw_hid_exchange([0x07, 0x42, 0, 0, 1, 0, 255, 255])

            kb.raw_hid_exchange([0xF0, 0, 1, 255, 0, 0], expect_reply=False)
            kb.raw_hid_exchange([0xF1], expect_reply=False)
        finally:
            kb.close()

        self.assertEqual(info[2:5], [1, 0, 255])
        self.assertEqual(num_leds[2:4], [80, 0])
        self.assertEqual(led0[4:7], [0x04, 0, 0])
        self.assertEqual(led79[4:7], [0x04, 5, 14])
        self.assertEqual(led80[5:7], [0xFF, 0xFF])
        self.assertEqual(mode[2:4], [1, 0])
        self.assertEqual(fastset[0:2], [0x07, 0x42])


if __name__ == "__main__":
    unittest.main()
