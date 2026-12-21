"""The report path for keys the key engine decides on RELEASE, end to end in
the simulator: matrix scan -> matrix_task -> action engine -> send_keycode ->
EP1.

A tap of a mod-tap key is pressed AND released at the moment the key goes up,
inside one matrix_task() batch. Batching once merged the two into a single
report that no longer contained the key, so the host never saw the tap
(tapped Esc on LCTL_T(KC_ESC) did nothing). matrix.c flush_pending_press()
fixed that; this test keeps it fixed.

The NuPhy Air60's default keymap has no mod-tap key, so the test patches one
entry of `keymaps` (CODE) after boot: layer 0, row 2, col 1 (KC_A) becomes
MT(MOD_LSFT, KC_A). Keycodes are little-endian 16-bit words.
"""

import unittest

from devices import BoardSim
from sim import Sim

SIM = Sim()
MT_LSFT_A = 0x2204        # QK_MOD_TAP | MOD_LSFT << 8 | KC_A
KC_A = 0x04
LSFT = 0x02


def setUpModule():
    reason = SIM.available()
    if reason:
        raise unittest.SkipTest(reason)


class TestModTapTap(unittest.TestCase):
    def _patch_mod_tap(self, kb, col, row):
        if kb.has_via:
            kb.raw_hid_exchange([0x05, 0, row, col, MT_LSFT_A >> 8, MT_LSFT_A & 0xFF])
        else:
            cols = kb.profile["cols"]
            addr = kb._a("keymaps") + (row * cols + col) * 2
            kb.cmd("set mem rom 0x%x 0x%02x 0x%02x" % (addr, MT_LSFT_A & 0xFF, MT_LSFT_A >> 8))

    def test_tap_reaches_host_as_press_then_release(self):
        kb = BoardSim()
        try:
            kb.boot(usb=True)
            kb.mark_usb_configured()
            col, row = kb.profile["key_a"]
            self._patch_mod_tap(kb, col, row)

            kb.matrix.press(col, row)
            # Undecided while held (well under the 200 ms tapping term): nothing
            # may go out yet -- not A, not Shift.
            kb.scan_for_report(max_hits=100)
            before = len(kb.ep1_keyboard_reports())
            kb.matrix.release(col, row)
            kb.scan_for_report(max_hits=400)          # release debounce, then the tap
            kb.scan_for_report(max_hits=200)          # and its release
            reps = kb.ep1_keyboard_reports()
        finally:
            kb.close()

        new = reps[before:]
        self.assertTrue(any(r[2] == KC_A and r[0] == 0 for r in new),
                        "the tap must reach the host as its own report carrying KC_A "
                        "without Shift; got %s" % new)
        self.assertTrue(new and new[-1][0] == 0 and not any(new[-1][2:]),
                        "and end with everything released; got %s" % new)
        self.assertFalse(any(r[0] & LSFT for r in new),
                         "a tap must never press Shift; got %s" % new)


if __name__ == "__main__":
    unittest.main()
