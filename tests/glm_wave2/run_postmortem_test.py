#!/usr/bin/env python3
"""run_postmortem_test.py — the fleet run postmortem verifier
(tools/fleet/run_postmortem.py, the automated run-outcome lane).

Pins the three-way verdict the lane_run.sh postmortem step reports for a
completed w82-run3 run directory, plus the parses feeding it:

  1. Pure verdict tier (never skips, fixture-free): classify() over the
     manifest facts — rc-0 self-exit + save = CLEAN FINISH (exit 0),
     clean exit without a save = NO SAVE FOUND (exit 3), rc nonzero
     (the rc-4 watchdog kill, negative signal kills), an uncollected
     guest (no returncode/ended_utc) and a STILL-ALIVE pid all = GUEST
     DIED EARLY (exit 2). The FIFO reply-class grammar pinned from the
     real runs (MEM/MEMW/CALLGUEST(F)/WALKTO(-ERR)/INPUT*, with
     CALLGUESTF tested before its prefix), the gamectl.log line walk
     (attach / REFUSE / SENT -> reply / `[tag] ARRIVED` / tail), the
     gamectl.sent.jsonl write-failure audit, and the shot census over
     both layouts (shots/ dir with mtimes vs the archived shots.list
     index).
  2. Synthetic .d2s tier (authored bytes, no game files): a v96-shaped
     save built from docs/reversing/D2S.md offsets feeds hero_progress
     (name/class/level/died/act, the "gf" stat list with the pinned
     widths — attributes 10 bits, derived 21, level 7, experience/gold
     32, zero-valued stats omitted) and wp_check's waypoint section
     (act-I bit0 Rogue Encampment pre-seeded, BIT1 COLD PLAINS the
     claim metric, bits 1+ only are witnesses). Full CLI runs over tmp
     run dirs (sandbox AND archive save layouts) pin the exit codes.
  3. Archive tier (SKIP when build/w82-run3/archive/runs is absent —
     completed-round build trees are deletable per AGENTS.md): the
     real runs — run25 (uncollected), run26 (clean, no save), run27
     (watchdog), run28 (the FIFO demo census), run50/52 (the walk
     arrivals + the tail save). Live tier (SKIP when absent):
     build/live-input-resume/run1, the one surviving sandbox save.

    python3 tests/glm_wave2/run_postmortem_test.py
"""
from __future__ import annotations

import calendar
import json
import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools" / "fleet"))
import run_postmortem as pm  # noqa: E402

ARCHIVE = REPO / "build" / "w82-run3" / "archive" / "runs"
LIVE_RUN1 = REPO / "build" / "live-input-resume" / "run1"
TOOL = REPO / "tools" / "fleet" / "run_postmortem.py"


# --------------------------------------------------------------------- #
# synthetic save builder (authored bytes; docs/reversing/D2S.md offsets)
# --------------------------------------------------------------------- #
def put_bits(buf: bytearray, pos: int, nbits: int, value: int) -> None:
    """LSB-first bit write (the mirror of d2s.c br_take)."""
    for i in range(nbits):
        if value >> i & 1:
            buf[(pos + i) // 8] |= 1 << ((pos + i) % 8)


GF_LIST = [(0, 10, 30), (1, 10, 10), (2, 10, 20), (3, 10, 25),
           (6, 21, 14080), (7, 21, 14080), (8, 21, 2560), (9, 21, 2560),
           (10, 21, 23552), (11, 21, 23552), (12, 7, 1)]
CSV_BITS = dict(pm.GF_CSV_BITS)


def gf_body(stats) -> bytes:
    """The body after 0x2FD: 'gf' tag read through the bit stream, then
    (9-bit id, value) pairs to the 0x1FF terminator, byte aligned."""
    bits = []
    for ch in "gf":
        bits += [(ord(ch) >> i) & 1 for i in range(8)]
    for sid, width, val in stats:
        bits += [(sid >> i) & 1 for i in range(9)]
        bits += [(val >> i) & 1 for i in range(width)]
    bits += [1] * 9                      # 0x1FF terminator
    while len(bits) % 8:
        bits.append(0)
    out = bytearray(len(bits) // 8)
    for i, b in enumerate(bits):
        if b:
            out[i // 8] |= 1 << (i % 8)
    return bytes(out)


def synth_d2s(*, level=1, exp=0, gold=0, act1=(1, 0, 0), died=False) -> bytes:
    """A v96-shaped save: header facts at the D2S.md offsets, a valid WS
    section (act-I bitfields `act1` per difficulty), w4, and a gf body
    with the fresh-hero stats plus nonzero experience/gold."""
    buf = bytearray(0x2FD)
    buf[0x00:0x04] = (0xAA55AA55).to_bytes(4, "little")
    buf[0x04:0x08] = (96).to_bytes(4, "little")
    buf[0x0C:0x10] = b"\x11\x22\x33\x44"              # checksum, unchecked
    name = b"FleetHero"
    buf[0x14:0x14 + len(name)] = name
    status = 0x20 | (0x08 if died else 0)
    buf[0x24] = status
    buf[0x28] = 4                                     # Barbarian
    buf[0x2B] = level
    buf[0x34:0x38] = (1791674683).to_bytes(4, "little")
    buf[0xA8] = 0x80                                  # Normal, act I, active
    for i, bits in enumerate(act1):
        buf[0xA9 + i] = 0                             # Nightmare/Hell idle
    buf[0x14F:0x14F + 2] = b"Wo"                      # quest tag start
    buf[0x279:0x27B] = b"WS"
    buf[0x27B:0x27F] = (1).to_bytes(4, "little")
    buf[0x27F:0x281] = (80).to_bytes(2, "little")
    for d, bits in enumerate(act1):
        off = 0x281 + d * 24
        buf[off:off + 2] = (0x0102).to_bytes(2, "little")
        buf[off + 2:off + 6] = bits.to_bytes(4, "little")
    buf[0x2C9] = 0x01
    buf[0x2CA:0x2CC] = b"w4"
    stats = list(GF_LIST)
    if exp:
        stats.append((13, CSV_BITS[13], exp))
    if gold:
        stats.append((14, CSV_BITS[14], gold))
    return bytes(buf) + gf_body(stats)


def write_run(tmp: Path, *, rc, elapsed=None, ended=None, timeout=2400,
              pid=999999, save: bytes | None = None, layout="sandbox",
              shots: int = 0) -> Path:
    run = tmp / "runX"
    (run / "shots").mkdir(parents=True)
    man = {"pid": pid, "guest_timeout_s": timeout,
           "started_utc": "2026-10-14T10:00:00Z"}
    if rc is not None:
        man["returncode"] = rc
    if elapsed is not None:
        man["elapsed"] = elapsed
    if ended is not None:
        man["ended_utc"] = ended
    if save is not None:
        d = (run / "sandbox" / "Diablo II" / "Save") if layout == "sandbox" \
            else (run / "save")
        d.mkdir(parents=True)
        (d / "FleetHero.d2s").write_bytes(save)
    for i in range(shots):
        p = run / "shots" / f"{i:02d}-shot.ppm"
        p.write_bytes(b"P6\n1 1\n255\n\x00\x00\x00")
    if shots:
        old = time.time() - 600
        for p in (run / "shots").iterdir():
            os.utime(p, (old, old))
    (run / "manifest.json").write_text(json.dumps(man))
    return run


# --------------------------------------------------------------------- #
# 1. the pure verdict
# --------------------------------------------------------------------- #
class VerdictTest(unittest.TestCase):
    def test_clean_finish(self):
        v, why = pm.classify(0, "2026-10-14T11:27:32Z", False, True,
                             1402.6, 2400)
        self.assertEqual((v, pm.VERDICT_EXIT[v]), ("clean finish", 0))
        self.assertIn("1402.6s", why)

    def test_no_save_found(self):
        v, why = pm.classify(0, "2026-10-14T11:27:32Z", False, False,
                             1402.6, 2400)
        self.assertEqual((v, pm.VERDICT_EXIT[v]), ("no save found", 3))
        self.assertIn("no .d2s", why)

    def test_watchdog_kill(self):
        v, why = pm.classify(4, "2026-10-14T12:10:10Z", False, True,
                             2400.061, 2400)
        self.assertEqual((v, pm.VERDICT_EXIT[v]), ("guest died early", 2))
        self.assertIn("watchdog", why)
        # the probe's kill code BEFORE any configured timeout
        v, why = pm.classify(4, "2026-10-14T10:01:30Z", False, True,
                             90.0, None)
        self.assertEqual(v, "guest died early")
        self.assertIn("before any recorded timeout", why)

    def test_signal_kill(self):
        v, why = pm.classify(-15, "2026-10-14T19:01:14Z", False, False,
                             265.7, 600)
        self.assertEqual(v, "guest died early")
        self.assertIn("signal 15", why)

    def test_uncollected_guest(self):
        v, _ = pm.classify(None, None, False, False, None, 2400)
        self.assertEqual(v, "guest died early")
        v, why = pm.classify(0, None, False, True, 10.0, 2400)
        self.assertEqual(v, "guest died early")  # no ended_utc -> not clean

    def test_live_guest_beats_everything(self):
        v, why = pm.classify(0, "2026-10-14T11:27:32Z", True, True,
                             100.0, 2400)
        self.assertEqual(v, "guest died early")
        self.assertIn("STILL ALIVE", why)

    def test_verdict_exit_table(self):
        self.assertEqual(pm.VERDICT_EXIT,
                         {"clean finish": 0, "guest died early": 2,
                          "no save found": 3})


# --------------------------------------------------------------------- #
# 2. the FIFO grammar
# --------------------------------------------------------------------- #
class FifoGrammarTest(unittest.TestCase):
    # reply lines pinned verbatim from build/w82-run3 runs 28/50/52
    REAL_REPLIES = [
        ("MEM addr=0079eb38 len=8 hex=4001000000000000", "mem"),
        ("MEMW addr=002ff800 len=8", "memw"),
        ("CALLGUEST addr=006446c0 args=2 eax=0000001a", "callguest"),
        ("CALLGUESTF addr=00456f0f ecx=00000000 args=0 eax=05473ee0",
         "callguestf"),
        ("WALKTO wx=26 wy=15 sx=-11664 sy=-80844 run=0 eax0=00000001 "
         "eax1=00000000", "walkto"),
        ("WALKTO-ERR blocked", "walkto_err"),
        ("MEM-ERR addr=deadbeef", "mem_err"),
        ("INPUT-SHOT 06-g0-spawn-map.ppm written width=800 height=600 "
         "present=1088", "shot"),
        ("INPUT-STREAM accepted line=1 added=1 steps=32", "input_stream"),
        ("INPUT done steps=58 presents=1505", "input"),
        ("FAIL cannot parse", "fail"),
    ]

    def test_reply_classes(self):
        for line, cls in self.REAL_REPLIES:
            self.assertEqual(pm.reply_class(line), cls, line)
        self.assertIsNone(pm.reply_class("STATS import_calls=1"))
        # CALLGUESTF must win over its CALLGUEST prefix
        self.assertNotEqual(pm.reply_class("CALLGUESTF addr=0 x"), "callguest")

    def test_gamectl_log_walk(self):
        log = "\n".join([
            "2026-10-14T15:33:23Z attached: run=/x/run28 pid=1340927",
            "2026-10-14T15:33:24Z SENT 'log GAMECTL-ATTACH' -> "
            "'INPUT-STREAM accepted line=1 added=1 steps=32'",
            "2026-10-14T15:33:26Z SENT 'call 0x6446c0 0x2ff800 0x2ff804' "
            "-> 'CALLGUEST addr=006446c0 args=2 eax=0000001a'",
            "2026-10-14T15:33:26Z SENT 'walkto 26 15' -> 'WALKTO wx=26 "
            "wy=15 sx=-11664 sy=-80844 run=0 eax0=00000001 eax1=00000000'",
            "2026-10-14T15:33:26Z WALKTO reply -> WALKTO wx=26 wy=15 "
            "sx=-11664 sy=-80844 run=0 eax0=00000001 eax1=00000000",
            "2026-10-14T15:40:00Z [g1] try 5: hero (5476,4747) err "
            "(0,-1) dist 1",
            "2026-10-14T15:40:01Z [g1] ARRIVED (within 3 subtiles)",
            "2026-10-14T15:41:00Z [park1] ARRIVED (within 3 subtiles)",
            "2026-10-14T15:42:00Z tail done; save CHANGED",
            "2026-10-14T15:43:00Z SENT 'shot gone' -> None",
            "2026-10-15T08:31:01Z REFUSE: guest pid 1340927 not alive",
            "garbage line without a timestamp",
        ])
        p = pm.parse_gamectl_log(log)
        self.assertTrue(p["attached"])
        self.assertEqual(p["refuse"], 1)
        self.assertEqual(p["commands"], 4)
        self.assertEqual(p["walkto_commands"], 1)
        self.assertEqual(p["unanswered_sends"], 1)
        self.assertEqual(p["sent_replies"].get("callguest"), 1)
        self.assertEqual(p["sent_replies"].get("walkto"), 1)
        self.assertEqual(p["sent_replies"].get("input_stream"), 1)
        # the WALKTO reply echo line is not a SENT record
        self.assertEqual(p["arrivals"], ["g1", "park1"])
        self.assertEqual(p["arrival_tags"], ["g1", "park1"])
        self.assertEqual(p["tail_save"], "CHANGED")
        self.assertEqual(p["last_utc"], "2026-10-15T08:31:01Z")

    def test_sent_jsonl_audit(self):
        p = pm.parse_sent_jsonl("\n".join([
            json.dumps({"seq": 1, "utc": "t", "line": "key TAB",
                        "written": True}),
            json.dumps({"seq": 2, "utc": "t", "line": "key TAB",
                        "error": "write-failed errno=9"}),
            "not json",
        ]))
        self.assertEqual(p, {"records": 2, "write_failures": 1})

    def test_shot_census_both_layouts(self):
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            now = calendar.timegm(time.gmtime())
            ended = time.strftime(pm.ISO_UTC, time.gmtime(now - 500))
            run = write_run(tmp, rc=0, ended=ended, shots=3)
            c = pm.shot_census(run, ended)
            self.assertEqual(c["count"], 3)
            self.assertEqual(c["source"], "shots/")
            self.assertAlmostEqual(c["last_shot_minus_end_s"], -100.0,
                                   delta=2.0)
            # the archived layout: the index survives, the frames do not
            arch = tmp / "arch"
            arch.mkdir()
            (arch / "shots.list").write_text("a.ppm\nb.ppm\n\nc.ppm\n")
            c = pm.shot_census(arch, "2026-10-14T10:05:00Z")
            self.assertEqual((c["count"], c["source"]),
                             (3, "shots.list (frames deleted at archive; "
                                 "index only)"))
            self.assertIsNone(c["last_shot_minus_end_s"])


# --------------------------------------------------------------------- #
# 3. the synthetic .d2s reads
# --------------------------------------------------------------------- #
class D2sReadTest(unittest.TestCase):
    def test_gf_stats_widths(self):
        stats, stop = pm.read_gf_stats(
            b"\x00" * 0x2FD + gf_body(GF_LIST + [(13, 32, 69)]))
        self.assertEqual(stop, "ok")
        by = {s["name"]: s for s in stats}
        self.assertEqual(by["strength"]["raw"], 30)
        self.assertEqual(by["life"]["display"], 55)     # 14080 >> 8
        self.assertEqual(by["level"]["raw"], 1)
        self.assertEqual(by["experience"]["raw"], 69)

    def test_gf_stats_stop_at_unknown_id(self):
        stats, stop = pm.read_gf_stats(
            b"\x00" * 0x2FD + gf_body(GF_LIST + [(400, 8, 1)]))
        self.assertIn("outside the pinned widths", stop)
        self.assertEqual(len(stats), len(GF_LIST))

    def test_hero_progress_fields(self):
        with tempfile.TemporaryDirectory() as td:
            save = Path(td) / "FleetHero.d2s"
            save.write_bytes(synth_d2s(exp=69, gold=500))
            h = pm.hero_progress(save)
        self.assertEqual(h["name"], "FleetHero")
        self.assertEqual(h["class"], "Barbarian")
        self.assertEqual(h["level"], 1)
        self.assertFalse(h["died"])
        self.assertEqual(h["stats"]["experience"], 69)
        self.assertEqual(h["stats"]["gold"], 500)
        self.assertEqual(h["stats"]["vitality"], 25)
        self.assertEqual(h["active_difficulty"], "Normal act 1")
        self.assertEqual(
            h["last_saved_utc"],
            time.strftime(pm.ISO_UTC, time.gmtime(1791674683)))
        self.assertIsNone(h["position"])
        self.assertIn("gamectl", h["position_note"])

    def test_hero_died_flag(self):
        with tempfile.TemporaryDirectory() as td:
            save = Path(td) / "FleetHero.d2s"
            save.write_bytes(synth_d2s(died=True))
            self.assertTrue(pm.hero_progress(save)["died"])

    def test_waypoint_state_via_wp_check(self):
        # the seed carries act-I bit0 only (the fleet's saturation);
        # the run save adds bit1 = Cold Plains — THE claim metric
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            seed = tmp / "seed.d2s"
            save = tmp / "FleetHero.d2s"
            seed.write_bytes(synth_d2s(act1=(1, 0, 0)))
            save.write_bytes(synth_d2s(act1=(0b11, 0, 0)))
            wp = pm.waypoint_state(save, seed)
        self.assertEqual(wp["verdict"], "CHANGED")
        self.assertEqual(wp["differing_bytes"], 1)
        self.assertTrue(wp["seed_act1_bit0_set"])
        self.assertTrue(wp["cold_plains_set"])
        self.assertEqual(wp["act1"]["Normal"]["bits"], [0, 1])
        self.assertEqual(wp["act1"]["Normal"]["named"],
                         ["Rogue Encampment", "Cold Plains"])
        self.assertFalse(wp["act1"]["Nightmare"]["cold_plains"])

    def test_waypoint_identical_vs_saturated_seed(self):
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            seed = tmp / "seed.d2s"
            save = tmp / "FleetHero.d2s"
            seed.write_bytes(synth_d2s(act1=(1, 0, 0)))
            save.write_bytes(synth_d2s(act1=(1, 0, 0)))
            wp = pm.waypoint_state(save, seed)
        self.assertEqual(wp["verdict"], "IDENTICAL")
        self.assertFalse(wp["cold_plains_set"])
        # bit0 alone witnesses nothing (the run55 control)
        self.assertTrue(wp["seed_act1_bit0_set"])

    def test_cli_exit_codes(self):
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            good = write_run(tmp / "a", rc=0, elapsed=100.0,
                             ended="2026-10-14T10:01:40Z",
                             save=synth_d2s(exp=69))
            proc = subprocess.run(
                [sys.executable, str(TOOL), str(good), "--json-only"],
                capture_output=True, text=True)
            self.assertEqual(proc.returncode, 0, proc.stderr)
            rep = json.loads(proc.stdout)
            self.assertEqual(rep["verdict"], "clean finish")
            self.assertEqual(rep["save"]["hero"]["stats"]["experience"], 69)
            # the archive layout (lane_run.sh save/ copy) is found too
            arc = write_run(tmp / "b", rc=0, elapsed=100.0,
                            ended="2026-10-14T10:01:40Z",
                            save=synth_d2s(), layout="archive")
            proc = subprocess.run(
                [sys.executable, str(TOOL), str(arc), "--json-only"],
                capture_output=True, text=True)
            self.assertEqual(proc.returncode, 0)
            self.assertEqual(json.loads(proc.stdout)["save"]["layout"],
                             "archive")
            # clean exit, no save anywhere -> exit 3
            bare = write_run(tmp / "c", rc=0, elapsed=100.0,
                             ended="2026-10-14T10:01:40Z")
            proc = subprocess.run(
                [sys.executable, str(TOOL), str(bare), "--json-only"],
                capture_output=True, text=True)
            self.assertEqual(proc.returncode, 3)
            self.assertEqual(json.loads(proc.stdout)["verdict"],
                             "no save found")
            # a watchdog kill with a save still parses it, exit 2
            dead = write_run(tmp / "d", rc=4, elapsed=2400.0,
                             ended="2026-10-14T10:40:00Z",
                             save=synth_d2s())
            proc = subprocess.run(
                [sys.executable, str(TOOL), str(dead), "--json-only"],
                capture_output=True, text=True)
            self.assertEqual(proc.returncode, 2)
            rep = json.loads(proc.stdout)
            self.assertEqual(rep["verdict"], "guest died early")
            self.assertIn("watchdog", rep["reason"])
            self.assertEqual(rep["save"]["hero"]["level"], 1)
            # no manifest at all -> operational error, exit 1
            proc = subprocess.run(
                [sys.executable, str(TOOL), str(tmp / "missing"),
                 "--json-only"], capture_output=True, text=True)
            self.assertEqual(proc.returncode, 1)
            self.assertIn("error", json.loads(proc.stdout))


# --------------------------------------------------------------------- #
# 4. the real archive (SKIP when the build tree is gone — AGENTS.md
#    deletes completed rounds; the code in git is the deliverable)
# --------------------------------------------------------------------- #
@unittest.skipUnless(ARCHIVE.is_dir(), "build/w82-run3/archive absent")
class ArchiveRunsTest(unittest.TestCase):
    def rep(self, name):
        return pm.build_report(ARCHIVE / name, pm.wp_check.DEFAULT_SEED)

    def test_run25_uncollected(self):
        # RUN3_SESSION: run25 — the guest exited before the attach; the
        # session died before the runner recorded any exit
        rep = self.rep("run25")
        self.assertEqual(rep["verdict"], "guest died early")
        self.assertIsNone(rep["guest"]["returncode"])
        self.assertFalse(rep["save"]["found"])

    def test_run26_clean_but_no_save(self):
        rep = self.rep("run26")
        self.assertEqual(rep["guest"]["returncode"], 0)
        self.assertEqual(rep["guest"]["elapsed_s"], 1402.622)
        self.assertEqual(rep["verdict"], "no save found")

    def test_run27_watchdog(self):
        rep = self.rep("run27")
        self.assertEqual(rep["guest"]["returncode"], 4)
        self.assertGreaterEqual(rep["guest"]["elapsed_s"], 2399.0)
        self.assertEqual(rep["verdict"], "guest died early")
        self.assertIn("watchdog", rep["reason"])

    def test_run28_fifo_demo(self):
        # the game-control demo: attach + read/write/call/walkto
        rep = self.rep("run28")
        g = rep["fifo"]["gamectl_log"]
        self.assertTrue(g["attached"])
        self.assertEqual(g["walkto_commands"], 1)
        self.assertEqual(g["sent_replies"].get("walkto"), 1)
        self.assertEqual(g["sent_replies"].get("callguest"), 1)
        self.assertEqual(g["sent_replies"].get("mem"), 3)
        self.assertGreater(g["sent_replies"].get("input_stream", 0), 0)
        self.assertEqual(rep["fifo"]["sent_jsonl"]["records"],
                         g["commands"])
        self.assertEqual(rep["verdict"], "guest died early")

    def test_run50_claim_arrivals_and_tail(self):
        # the panel-claim run: one walk arrival + the save CHANGED tail;
        # the guest was SIGTERM'd at lane cleanup
        rep = self.rep("run50")
        g = rep["fifo"]["gamectl_log"]
        self.assertEqual(g["arrivals"], ["g1"])
        self.assertEqual(g["tail_save"], "CHANGED")
        self.assertEqual(rep["guest"]["returncode"], -15)
        self.assertEqual(rep["verdict"], "guest died early")

    def test_run52_parking_ladder(self):
        rep = self.rep("run52")
        self.assertEqual(rep["fifo"]["gamectl_log"]["arrival_tags"],
                         [f"park{i}" for i in range(1, 7)])
        self.assertEqual(
            rep["fifo"]["gamectl_log"]["sent_replies"].get("callguestf"),
            46)


@unittest.skipUnless(LIVE_RUN1.is_dir(), "build/live-input-resume absent")
class LiveRun1Test(unittest.TestCase):
    def test_sandbox_save_parsed(self):
        # the one surviving sandbox save: a fresh hero whose waypoint
        # block is byte-identical to the saturated seed (bit0 set in all
        # three difficulties, Cold Plains clear)
        rep = pm.build_report(LIVE_RUN1, pm.wp_check.DEFAULT_SEED)
        self.assertTrue(rep["save"]["found"])
        self.assertEqual(rep["save"]["layout"], "sandbox")
        h = rep["save"]["hero"]
        self.assertEqual(h["name"], "FleetHero")
        self.assertEqual(h["class"], "Barbarian")
        self.assertEqual(h["level"], 1)
        self.assertEqual(h["stats"]["strength"], 30)
        self.assertEqual(h["stats"]["life"], 55)
        wp = rep["save"]["waypoints"]
        self.assertEqual(wp["verdict"], "IDENTICAL")
        self.assertTrue(wp["seed_act1_bit0_set"])
        self.assertFalse(wp["cold_plains_set"])
        for d in ("Normal", "Nightmare", "Hell"):
            self.assertEqual(wp["act1"][d]["bits"], [0])
        self.assertEqual(rep["verdict"], "guest died early")


if __name__ == "__main__":
    unittest.main()
