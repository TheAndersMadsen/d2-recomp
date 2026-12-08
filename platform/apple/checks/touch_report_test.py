#!/usr/bin/env python3
"""touch_report.py against a small made-up trace: the lines the app writes
(app_main.c, trace_touch and trace_hud), some with the prefix a phone's log
gives them."""
import importlib.util
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SPEC = importlib.util.spec_from_file_location(
    "touch_report", os.path.join(HERE, "..", "scripts", "touch_report.py"))
touch_report = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(touch_report)

PHONE = "2026-12-08 10:06:42.901 d2r-ios[38710:3410003] "
LOG = [
    "d2r-play: hud 1@900 layout=1 mode=world window=951x669 safe=0,0,951x635 image=0,0,892x669 "
    "knob=97,605,0 shown=1 controls=4",
    "d2r-play: hud 1@900 item=attack at=733,543,124x124 shape=1 glyph=22 tone=0 pressed=0 lit=0 dim=0 "
    "faint=1 hollow=1 icon=0 label=Talk",
    "d2r-play: hud 1@900 item=cast3 at=739,488,48x48 shape=1 glyph=11 tone=2 pressed=0 lit=0 dim=0 "
    "faint=1 hollow=0 icon=0 label=F3",
    "d2r-play: hud 1@900 item=hero at=727,6,52x44 shape=0 glyph=3 tone=0 pressed=0 lit=0 dim=0 faint=0 "
    "hollow=0 icon=0 label=Hero",
    "d2r-play: hud 1@900 item=stick at=35,543,124x124 shape=3 glyph=255 tone=0 pressed=0 lit=0 dim=0 "
    "faint=1 hollow=1 icon=0 label=-",
    # the main button, twice: dead centre, then 31 pt right of it
    PHONE + "d2r-touch: [1000] down f=1a2b src=finger at=795,605 on=attack game=570,434 mode=world",
    PHONE + "d2r-touch: [1120] up f=1a2b src=finger at=795,606 on=attack held=120 reach=1 from=795,605",
    PHONE + "d2r-touch: [2000] down f=1a2c src=finger at=826,605 on=attack game=592,434 mode=world",
    PHONE + "d2r-touch: [2200] up f=1a2c src=finger at=826,605 on=attack held=200 reach=0 from=826,605",
    # F3 past its drawn rim (24 pt) but inside the 5 pt a touch still counts
    PHONE + "d2r-touch: [3000] down f=1a2d src=finger at=790,512 on=cast3 game=566,367 mode=world",
    PHONE + "d2r-touch: [3080] up f=1a2d src=finger at=790,512 on=cast3 held=80 reach=0 from=790,512",
    # 4 pt further: between the keys, where a touch does nothing
    PHONE + "d2r-touch: [4000] down f=1a2e src=finger at=796,512 on=gap game=571,367 mode=world",
    PHONE + "d2r-touch: [4090] up f=1a2e src=finger at=796,512 on=gap held=90 reach=0 from=796,512",
    # the stick in use is not "beside" anything; a tap in its part of the screen may be
    PHONE + "d2r-touch: [5000] down f=1a2f src=finger at=97,605 on=stick game=69,434 mode=world",
    PHONE + "d2r-touch: [7000] up f=1a2f src=finger at=140,600 on=stick held=2000 reach=43 from=97,605",
    # a script's finger on a square key
    "d2r-touch: [8000] down f=9103 src=script at=753,28 on=hero game=540,20 mode=world",
    "d2r-touch: [8080] up f=9103 src=script at=753,28 on=hero held=80 reach=0 from=753,28",
    # the controls move: a new listing, and the same point now belongs to nothing
    "d2r-play: hud 2@9000 layout=1 mode=menu window=951x669 safe=0,0,951x635 image=0,0,892x669 "
    "knob=0,0,0 shown=1 controls=1",
    "d2r-play: hud 2@9000 item=select at=733,543,124x124 shape=1 glyph=7 tone=0 pressed=0 lit=0 dim=0 "
    "faint=1 hollow=1 icon=0 label=Select",
    PHONE + "d2r-touch: [9500] down f=1a30 src=finger at=753,28 on=picture game=540,20 mode=menu",
    # ... and never comes up in this log
]


class TouchReport(unittest.TestCase):
    def setUp(self):
        self.touches = touch_report.parse(LOG)

    def test_every_finger_is_read_with_the_controls_of_its_time(self):
        self.assertEqual(len(self.touches), 7)
        first, last = self.touches[0], self.touches[-1]
        self.assertEqual((first["x"], first["y"], first["on"], first["held"], first["reach"]),
                         (795, 605, "attack", 120, 1))
        self.assertEqual(first["controls"]["attack"], (733, 543, 124, 124, 1))
        self.assertEqual(first["window"], (951, 669))
        self.assertEqual(sorted(last["controls"]), ["select"])   # the later listing, not the first
        self.assertIsNone(last["held"])                          # it never came up
        self.assertEqual(self.touches[5]["src"], "script")

    def test_offsets_and_the_rim(self):
        table = touch_report.per_control(self.touches)
        self.assertEqual(sorted(table), ["attack", "cast3", "hero"])   # the stick's ring is no key
        attack = table["attack"]
        self.assertEqual((attack["presses"], attack["held"], attack["past_rim"]), (2, 160, 0))
        self.assertAlmostEqual(attack["dx"], 15.5)
        self.assertAlmostEqual(attack["off"], 0.25)
        cast3 = table["cast3"]
        self.assertEqual((cast3["presses"], cast3["past_rim"]), (1, 1))  # 27 pt from the middle of a 24 pt key
        self.assertAlmostEqual(table["hero"]["off"], 0.0)

    def test_beside_a_control(self):
        close = touch_report.beside(self.touches, 12)
        self.assertEqual([(t["t"], name, round(g)) for t, name, g in close], [(4000, "cast3", 4)])
        self.assertEqual(touch_report.beside(self.touches, 3), [])
        # A tap in the stick's part of the screen counts, the stick in use does not.
        tap = dict(self.touches[4], held=90, reach=2, x=735, y=520)
        self.assertEqual([name for _, name, _ in touch_report.beside([tap], 12)], ["cast3"])

    def test_gap_is_measured_from_where_a_touch_counts(self):
        self.assertEqual(touch_report.gap((739, 488, 48, 48, 1), 763 + 29, 512), 0)
        self.assertAlmostEqual(touch_report.gap((739, 488, 48, 48, 1), 763 + 40, 512), 11)
        self.assertEqual(touch_report.gap((727, 6, 52, 44, 0), 725, 4), 0)
        self.assertAlmostEqual(touch_report.gap((727, 6, 52, 44, 0), 720, 30), 5)

    def test_report_text(self):
        text = touch_report.report(self.touches)
        self.assertIn("7 fingers down (6 by hand, 1 by script)", text)
        self.assertIn("beside a control (no more than 12 pt from where it would have counted): 1", text)
        self.assertIn("came down on gap, 4 pt from cast3", text)
        self.assertIn("other: 1 between the keys or just off the rim of one (it does nothing)", text)
        self.assertIn("stick: 1 uses, held 2000 ms and pushed 43 pt (medians); taps among them: 0", text)
        self.assertIn("by screen: menu 1, world 6", text)
        only_script = touch_report.report(self.touches, by="script")
        self.assertIn("1 fingers down (0 by hand, 1 by script)", only_script)
        self.assertIn("no finger came down", touch_report.report([]))

    def test_fingers_that_came_down_at_the_edge_of_the_screen(self):
        log = LOG[:5] + [
            # up from the bottom edge, as one leaves the app: held back, then let run
            PHONE + "d2r-touch: [1000] down f=2a01 src=finger at=803,661 on=edge game=720,592 mode=world",
            PHONE + "d2r-touch: [1116] up f=2a01 src=finger at=744,356 on=edge held=116 reach=311 from=803,661",
            # the same spot pressed and held: the main button after all
            PHONE + "d2r-touch: [2000] down f=2a02 src=finger at=803,661 on=edge game=720,592 mode=world",
            PHONE + "d2r-touch: [2300] up f=2a02 src=finger at=804,660 on=attack held=300 reach=1 from=803,661",
            # down from the top beside a key, and the app went away under it
            PHONE + "d2r-touch: [3000] down f=2a03 src=finger at=760,3 on=edge game=545,2 mode=world",
        ]
        touches = touch_report.parse(log)
        self.assertEqual([(t["on"], t["edge"]) for t in touches],
                         [("edge", True), ("attack", True), ("edge", True)])
        table = touch_report.per_control(touches)
        self.assertEqual(sorted(table), ["attack"])              # counted as what it turned out to be,
        self.assertAlmostEqual(table["attack"]["dy"], 56.0)      # where it came down
        self.assertEqual(touch_report.beside(touches, 12), [])   # a swipe by a key is no missed key
        text = touch_report.report(touches)
        self.assertIn("other: 2 swiped from the top or bottom edge of the screen", text)
        self.assertIn("at the screen's edge and not swipes: 1 (attack 1)", text)


if __name__ == "__main__":
    unittest.main()
