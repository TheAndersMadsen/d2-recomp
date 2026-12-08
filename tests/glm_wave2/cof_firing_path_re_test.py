#!/usr/bin/env python3
"""cof_firing_path_re_test.py — which side fires skill/attack event frames
in the 1.14d monolith: the COF file's keyframe bytes or the AnimData
record's event bytes (wave 44, bench #45, lane glm2-cof-firing-path-re).

VERDICT (code-level, from this lane's Ghidra trace + Python census of the
sandbox Game.exe, sha256 631066c1649c…adaaf): the ANIMDATA RECORD drives
event-frame firing; the COF keyframe row is never read at fire time.

  - the record is cached on the unit at +0x50 (FUN_00620f00; nth0
    first-match lookup per NTH_SEMANTICS_RE.md); FUN_00623f50 scales the
    record speed (+0xc) into unit+0x4c/+0x3c; anim init FUN_005533d0 sets
    unit+0x48 = record frames (+8) << 8.
  - per-tick fire-latch FUN_00623e00: clears unit+0x4e, advances the
    fixed-point accumulator unit+0x44 += (short)unit+0x4c, and for every
    frame f crossed scans record->events[f] (record + 0x10 + f, capped at
    0x90 = 144) against codes 1..4, latching the code into unit+0x4e.
  - consumers: FUN_00463390 (mode-finish switch), FUN_005a8670, getter
    FUN_005dc920; attack pacing scans FUN_00621920 via FUN_0063e6b0.
  - the client queue path (FUN_005539b0/FUN_00553b10/FUN_00553c70/
    FUN_00553dc0 after FUN_005533d0) pre-queues the same record events
    through FUN_005417d0 (push FUN_005416b0, clear FUN_00540e60).
  - COF cache roots (0x7a78f0/0x7a8100) are referenced ONLY by the
    render/DCC module — none of it reaches the fire path. The dead twin
    latch FUN_006218d0 has zero callers and zero data references.
  - third buffer, not COF: sequence-object animations (unit+0x30 != 0)
    read a 6-byte-stride per-object row (FUN_006634c0:
    *(byte*)(obj + 5 + frame*6)) and the tick latch latches nothing.

Cross-checked against the trigger-corpus facts (132-file table):
MPA1HTH (18 frames @ speed 192) has events[6] = 0x01 -> the latch fires
code 1 when frame 6 is crossed, i.e. after 6*256/192 = 8 game ticks;
MPA2HTH (17 @ 184) events[7] = 0x02 -> tick 10. The 144 cap identifies
the buffer: a COF keyframe row would cap at frames_per_dir (<= 38 in the
whole corpus); the code caps at 0x90.

Layers (stdlib-only, deterministic):
  1. Rule-mirror tier (never skips): faithful Python mirrors of the
     FUN_00623e00 tick latch and the FUN_005539b0 queue fill, driven by
     authored 160-byte record images shaped like the corpus pins, plus
     the COF-independence property (the mirrors accept only the record
     image; authored COF keyframe bytes are inert by construction), the
     144 cap, the seq-object negative, and doc-drift pins.
  2. Artifact tier (SKIP when build/glm2-cof-firing-path-re/ is absent):
     the Ghidra probe JSONs must pin the containers, the closed COF-root
     referer set, the zero-xref dead twin, the FUN_006634c0 6-stride
     shape, and rerun stability (byte-identical probe outputs x2).
  3. Real tier (SKIP when the sandbox Game.exe is absent): sha256 check
     plus a fresh machine-code census — every byte access of the shape
     [base+idx+0x10] (SIB disp8, opcode families cmp-imm/cmp-r8/mov-r8/
     movzx) must match the pinned site sets, and the raw instruction
     cites must sit where the doc says.
"""

import hashlib
import json
import os
import struct
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LANE = os.path.join(REPO, "build", "glm2-cof-firing-path-re")
DOC = os.path.join(REPO, "docs", "fleet", "COF_FIRING_PATH_RE.md")

SANDBOX_SHA = "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf"

# rerun-stability pins (sha256 prefixes of the three Ghidra probe outputs)
PROBE_SHA = {
    "probe_out.json": "cfe8e0720b01828d",
    "probe2_out.json": "f37db399bd447592",
    "probe3_out.json": "48d949682d28b638",
}
PROBE_RERUNS = ("probe_rerun4.json", "probe_rerun5.json")
PROBE2_RERUNS = ("probe2_rerun4.json", "probe2_rerun5.json")
PROBE3_RERUNS = ("probe3_rerun4.json", "probe3_rerun5.json")

# doc pins: every one of these tokens must appear EXACTLY ONCE in the doc
DOC_ONCE = [
    "FUN_00623e00", "FUN_00620f00", "FUN_00623f50", "FUN_005533d0",
    "FUN_005539b0", "FUN_00553b10", "FUN_00553c70", "FUN_00553dc0",
    "FUN_00621920", "FUN_006634c0", "FUN_0066aa80", "FUN_0062a710",
    "FUN_005cdd30", "FUN_0063e6b0", "FUN_005417d0", "FUN_005dc920",
    "FUN_005a8670", "FUN_00463390", "FUN_006218d0", "FUN_0046e740",
    "FUN_0046f650",
    "0x623e0c", "0x623e9c", "0x621971", "0x553a67", "0x553bff",
    "0x553d5f", "0x553e93", "0x5cdda8", "0x66aab8", "0x6b41e3",
    "0x4f6d79", "0x55acd9", "0x7a78f0", "0x7a8100",
]
DOC_MAX_LINES = 70

RECORD_STRIDE = 160          # 8 name + 4 frames + 2 speed + 2 pad + 144 events
EVENTS_OFF = 0x10            # events row offset inside the record
EVENTS_CAP = 0x90            # 144 — the latch scan cap


def record_image(name: bytes, frames: int, speed: int, events: bytes) -> bytes:
    """Authored 160-byte AnimData record image (layout per NTH_SEMANTICS_RE:
    name[8] u32-frames u16-speed u16-pad events[144])."""
    assert len(name) <= 8 and len(events) == 144
    return struct.pack("<8sIH2x144s", name, frames, speed, events)


def make_unit(rec, speed, frames, seqframe=0):
    """Unit anim-state mirror: fields as the 1.14d unit struct uses them."""
    return {
        "f30": 0,                # sequence object (0 = AnimData path)
        "f34": 0, "f3c": 0,      # seq-object rate/end variants
        "f44": seqframe * 0x100,  # fixed-point frame accumulator
        "f48": frames << 8,       # end = record frames << 8
        "f4c": speed,             # scaled record speed (per game tick)
        "f4e": 0,                 # latched event code
        "f50": rec,               # the AnimData record image (or None)
        "seqframe": seqframe,
    }


def tick_latch(unit):
    """Mirror of FUN_00623e00 (1.14d Game.exe @0x623e00): one game tick.

    Clears unit+0x4e, advances the accumulator by unit+0x4c, then latches
    the event code of every frame crossed: events[f] in 1..4, f < 0x90.
    """
    unit["f4e"] = 0
    if unit["f30"]:
        # sequence-object path: the tick advances but latches NOTHING
        unit["f38"] = unit.get("f38", 0) + unit["f3c"]
        if unit["f34"] and unit["f38"] >= unit["f34"]:
            unit["f38"] -= unit["f34"]
        return
    rec = unit["f50"]
    f = unit["f44"] >> 8
    if unit["f4c"] > 0xFF:
        f += 1
    acc = unit["f44"] + unit["f4c"]
    unit["f44"] = acc

    def scan(lo, hi):
        """inclusive scan of [lo, hi] against the record events row"""
        if rec is None:
            return
        while lo <= hi:
            if 0 <= lo < EVENTS_CAP:
                code = rec[EVENTS_OFF + lo]
                if code in (1, 2, 3, 4):
                    unit["f4e"] = code
            lo += 1

    if unit["f48"] <= acc:
        while True:
            end = unit["f48"] >> 8
            scan(f, end - 1)
            unit["f44"] -= unit["f48"]
            f = 0
            unit["f44"] += unit["seqframe"] * 0x100
            if unit["f48"] > unit["f44"]:
                break
    scan(f, unit["f44"] >> 8)


def queue_fill(game_seq, unit):
    """Mirror of FUN_005539b0 (0x5539b0): pre-queue crossed event frames.

    Returns [(idx, frame, code)] as queued; also mirrors the final
    set-frame call as ("set", idx) when nothing fires.
    """
    speed = unit["f4c"] if unit["f30"] == 0 else unit["f3c"]
    end = unit["f48"] if unit["f30"] == 0 else unit["f34"]
    rec = unit["f50"]
    if speed == 0:
        return [("set", game_seq + 2)]
    seqframe = unit["seqframe"]
    acc = seqframe * 0x100 + speed
    i = seqframe
    fired = []
    idx = game_seq
    aux = 0
    if acc < end:
        while True:
            target = acc >> 8
            idx += 1
            while i <= target and i < EVENTS_CAP:
                ev = rec[EVENTS_OFF + i] if rec is not None else 0
                if ev:
                    if ev in (1, 2, 4):
                        fired.append((idx, i, ev))
                        aux += 1
                    elif ev == 3:
                        fired.append((idx, i, ev))
                i += 1
            acc += speed
            if acc >= end:
                break
    if idx == game_seq:
        idx += 1
    if not fired:
        fired.append(("set", idx + 1))
    unit["f44"] = game_seq << 8
    return fired


class RuleMirror(unittest.TestCase):
    """Tier 1 — the determination as a testable rule (never skips)."""

    def test_10_record_closes_at_160(self):
        # 8 name + 4 frames + 2 speed + 2 pad + 144 events == 160 == stride
        img = record_image(b"MPA1HTH\0", 18, 192, bytes(144))
        self.assertEqual(len(img), RECORD_STRIDE)
        self.assertEqual(struct.unpack_from("<I", img, 8)[0], 18)
        self.assertEqual(struct.unpack_from("<H", img, 12)[0], 192)
        self.assertEqual(img[0x0E:0x10], b"\0\0")
        self.assertEqual(len(img[EVENTS_OFF:]), 144)

    def test_20_tick_latch_fires_corpus_pins(self):
        # MPA1HTH (trigger-corpus-sweep pin): 18 frames @ 192, events[6]=0x01
        ev = bytearray(144)
        ev[6] = 1
        unit = make_unit(record_image(b"MPA1HTH\0", 18, 192, bytes(ev)), 192, 18)
        latch_frames = []
        for tick in range(1, 25):  # full 24-tick animation (18*256/192)
            tick_latch(unit)
            if unit["f4e"] == 1:
                latch_frames.append((tick, (unit["f44"]) >> 8))
        # code 1 latched from the frame-6 crossing (tick 8); the inclusive
        # scan window keeps it latched while it still covers frame 6
        self.assertEqual(latch_frames, [(8, 6), (9, 6), (10, 7)])

        # MPA2HTH: 17 frames @ 184, events[7]=0x02 -> first latch at tick 10
        ev = bytearray(144)
        ev[7] = 2
        unit = make_unit(record_image(b"MPA2HTH\0", 17, 184, bytes(ev)), 184, 17)
        first = None
        for tick in range(1, 30):
            tick_latch(unit)
            if unit["f4e"] == 2:
                first = (tick, unit["f44"] >> 8)
                break
        self.assertEqual(first, (10, 7))

    def test_30_cof_keyframes_are_inert(self):
        # THE differential: firing follows the RECORD, never the COF.
        # The mirrors accept only the record image; authored COF bytes
        # (same keyframe row in both cases) cannot influence the result.
        cof_keyframe_row_says_frame6 = bytes([6]) + bytes(31)  # frames_per_dir=32

        ev_a = bytearray(144)
        ev_a[6] = 1                      # record A: hit on frame 6
        unit_a = make_unit(record_image(b"MPA1HTH\0", 18, 192, bytes(ev_a)), 192, 18)
        ev_b = bytearray(144)
        ev_b[6] = 0                      # record B: hit MOVED to frame 7,
        ev_b[7] = 1                      # COF untouched (still says frame 6)
        unit_b = make_unit(record_image(b"MPA1HTH\0", 18, 192, bytes(ev_b)), 192, 18)

        first_a = first_b = None
        for tick in range(1, 25):
            tick_latch(unit_a)
            if first_a is None and unit_a["f4e"] == 1:
                first_a = (tick, unit_a["f44"] >> 8)
            tick_latch(unit_b)
            if first_b is None and unit_b["f4e"] == 1:
                first_b = (tick, unit_b["f44"] >> 8)
        self.assertEqual(first_a, (8, 6))
        self.assertEqual(first_b, (10, 7))  # 7*256/192 -> first k with (k*192)>>8 >= 7 is 10

    def test_31_cof_move_tick_check(self):
        # exact tick for frame 7 @ speed 192: (k*192)>>8 == 7 -> k = 10
        ev = bytearray(144)
        ev[7] = 1
        unit = make_unit(record_image(b"MPA1HTH\0", 18, 192, bytes(ev)), 192, 18)
        first = None
        for tick in range(1, 25):
            tick_latch(unit)
            if unit["f4e"] == 1:
                first = (tick, unit["f44"] >> 8)
                break
        self.assertEqual(first, (10, 7))

    def test_40_cap_is_144_not_frames_per_dir(self):
        # the record's event row is exactly 144 bytes: a COF keyframe row
        # would instead be frames_per_dir long (<= 38 in the whole corpus).
        # The mirrors bound-check at 0x90 like FUN_00623e00 does.
        ev = bytearray(144)
        ev[6] = 1
        img = record_image(b"MPA1HTH\0", 38, 256, bytes(ev))
        self.assertEqual(len(img[EVENTS_OFF:]), 144)   # row ends at +0x100
        self.assertEqual(EVENTS_CAP, 0x90)
        self.assertLess(38, EVENTS_CAP)                # frames_per_dir < cap
        unit = make_unit(img, 256, 38)
        first = None
        for tick in range(1, 50):
            tick_latch(unit)
            if unit["f4e"] == 1:
                first = tick
                break
        self.assertEqual(first, 6)  # frame 6 fires at tick 6 (speed 256), within the cap

    def test_50_sequence_object_latches_nothing(self):
        # unit+0x30 != 0 (sequence object): the tick path never latches
        unit = make_unit(None, 0, 0)
        unit["f30"] = 0x623b10  # any non-null object
        unit["f3c"] = 0x100
        unit["f34"] = 0x1000
        unit["f38"] = 0
        for _ in range(16):
            tick_latch(unit)
        self.assertEqual(unit["f4e"], 0)

    def test_60_queue_fill_codes_and_frames(self):
        # FUN_005539b0 mirror: codes 1/2/4 queued with aux++, 3 without;
        # frames are the record's event frames, in order.
        ev = bytearray(144)
        ev[3] = 1
        ev[5] = 3
        ev[9] = 2
        ev[11] = 4
        unit = make_unit(record_image(b"XXA1HTH\0", 14, 64, bytes(ev)), 64, 14)
        fired = queue_fill(0, unit)
        self.assertEqual([(f, c) for _, f, c in fired], [(3, 1), (5, 3), (9, 2), (11, 4)])
        # the queue index counts GAME TICKS (outer passes), not frames:
        # at speed 64 each frame takes 4 ticks, so idx = 4 * frame
        self.assertEqual([i for i, _, _ in fired], [12, 20, 36, 44])
        # zero-speed early-out shape
        unit0 = make_unit(record_image(b"XXA1HTH\0", 14, 0, bytes(144)), 0, 14)
        self.assertEqual(queue_fill(0, unit0)[0][0], "set")


class DocPins(unittest.TestCase):
    """Doc-drift guard: every pinned token exactly once, <= 70 lines."""

    def setUp(self):
        if not os.path.exists(DOC):
            self.skipTest("docs/fleet/COF_FIRING_PATH_RE.md absent")
        with open(DOC, encoding="utf-8") as f:
            self.doc = f.read()

    def test_70_line_budget(self):
        self.assertLessEqual(len(self.doc.rstrip("\n").split("\n")), DOC_MAX_LINES)

    def test_71_pins_appear_exactly_once(self):
        for tok in DOC_ONCE:
            self.assertEqual(self.doc.count(tok), 1, f"pin {tok} must appear once")

    def test_72_required_facts(self):
        for fact in ("cfe8e0720b01828d", "f37db399bd447592", "48d949682d28b638",
                     "MPA1HTH", "MPA2HTH", "events[144]", "631066c1649c"):
            self.assertIn(fact, self.doc)


def _load_json(name):
    path = os.path.join(LANE, name)
    if not os.path.exists(path):
        return None
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def _sha256_of(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


class Artifacts(unittest.TestCase):
    """Tier 2 — the Ghidra probe outputs (SKIP if build/ pruned)."""

    def setUp(self):
        self.p1 = _load_json("probe_out.json")
        self.p2 = _load_json("probe2_out.json")
        self.p3 = _load_json("probe3_out.json")
        if self.p1 is None and self.p2 is None and self.p3 is None:
            self.skipTest("build/glm2-cof-firing-path-re/ probe outputs absent")

    def test_80_probe_site_containers(self):
        if self.p1 is None:
            self.skipTest("probe_out.json absent")
        want = {
            "0x553a67": "FUN_005539b0", "0x553bff": "FUN_00553b10",
            "0x553d5f": "FUN_00553c70", "0x553e93": "FUN_00553dc0",
            "0x621971": "FUN_00621920",
        }
        for site, fn in want.items():
            self.assertEqual(self.p1["probes"][site]["container"], fn)
            self.assertEqual(self.p1["probes"][site]["entry"], fn[4:])

    def test_81_cof_roots_render_only(self):
        if self.p1 is None:
            self.skipTest("probe_out.json absent")
        render = {"FUN_00470200", "FUN_00470290", "FUN_0046f440",
                  "FUN_0046f650", "FUN_0046e740", "FUN_0046f310",
                  "FUN_0046f3f0"}
        for root in ("0x7a78f0", "0x7a8100"):
            rows = self.p1["cof_root_refs"][root]
            self.assertTrue(rows, f"{root} must have references")
            for row in rows:
                self.assertIn(row["fn"], render,
                              f"{root} referenced outside the render set: {row}")
        # the unit record-cache setter is called from exactly two functions
        fns = {r["fn"] for r in self.p1["ref_sets"]["0x620f00"]
               if r["type"].startswith("UNCONDITIONAL")}
        self.assertEqual(fns, {"FUN_005533d0", "FUN_00623f50"})

    def test_82_dead_twin_zero_xrefs(self):
        if self.p2 is None:
            self.skipTest("probe2_out.json absent")
        self.assertEqual(self.p2["xrefs"]["0x6218d0"], [])

    def test_83_alternate_source_is_6_stride(self):
        if self.p2 is None:
            self.skipTest("probe2_out.json absent")
        code = self.p2["decomp"]["0x6634c0"]["code"]
        self.assertIn("param_1 + 5 +", code)
        self.assertIn("* 6", code)

    def test_84_tick_latch_decompile_shape(self):
        if self.p3 is None:
            self.skipTest("probe3_out.json absent")
        code = self.p3["decomp"]["0x623e00"]["code"]
        self.assertIn("param_1 + 0x4e", code)
        self.assertIn("param_1 + 0x50", code)
        self.assertIn("0x10 + iVar2", code)
        self.assertIn("0x90", code)

    def test_85_rerun_stability(self):
        for base, reruns in (("probe_out.json", PROBE_RERUNS),
                             ("probe2_out.json", PROBE2_RERUNS),
                             ("probe3_out.json", PROBE3_RERUNS)):
            path = os.path.join(LANE, base)
            if not os.path.exists(path):
                self.skipTest(f"{base} absent")
            digest = _sha256_of(path)
            self.assertTrue(digest.startswith(PROBE_SHA[base]),
                            f"{base} sha drift: {digest[:16]}")
            for r in reruns:
                rp = os.path.join(LANE, r)
                if not os.path.exists(rp):
                    continue
                self.assertEqual(_sha256_of(rp), digest, f"{r} differs from {base}")


class RealBinary(unittest.TestCase):
    """Tier 3 — fresh census over the sandbox Game.exe (SKIP if absent)."""

    def setUp(self):
        self.exe = os.path.join(LANE, "Game.exe")
        if not os.path.exists(self.exe):
            self.skipTest("sandbox Game.exe absent (regenerable; see lane outbox)")
        with open(self.exe, "rb") as f:
            self.data = f.read()

    def test_90_sandbox_sha(self):
        self.assertEqual(hashlib.sha256(self.data).hexdigest(), SANDBOX_SHA)

    def _sections(self):
        pe = struct.unpack_from("<I", self.data, 0x3C)[0]
        nsec = struct.unpack_from("<H", self.data, pe + 6)[0]
        opt = struct.unpack_from("<H", self.data, pe + 20)[0]
        base = struct.unpack_from("<I", self.data, pe + 24 + 28)[0]
        out = []
        for i in range(nsec):
            off = pe + 24 + opt + 40 * i
            vsize, va, rsize, rptr = struct.unpack_from("<IIII", self.data, off + 8)
            chars = struct.unpack_from("<I", self.data, off + 36)[0]
            if chars & 0x20000000:  # IMAGE_SCN_MEM_EXECUTE
                out.append((base + va, self.data[rptr:rptr + rsize]))
        return out

    def _sites(self, modrm_off, opcode_pred):
        """all [base+index+disp8] sites (mod=01, rm=100/SIB) whose ModRM byte
        sits at i+modrm_off and satisfy opcode_pred — returns set of VAs"""
        found = set()
        for va0, blob in self._sections():
            n = len(blob)
            for i in range(n - 6):
                if not opcode_pred(blob, i):
                    continue
                m = blob[i + modrm_off]
                if (m & 0xC7) != 0x44:  # mod=01, rm=100 (SIB follows)
                    continue
                if blob[i + modrm_off + 2] == 0x10:  # sib at +1, disp8 at +2
                    found.add(va0 + i)
        return found

    def test_91_movzx_census(self):
        want = {0x553A67, 0x553BFF, 0x553D5F, 0x553E93, 0x55ACD9, 0x621971}
        got = self._sites(
            2, lambda b, i: b[i] == 0x0F and b[i + 1] in (0xB6, 0xB7, 0xBE))
        self.assertEqual(got, want,
                         f"movzx census drift: {sorted(hex(x) for x in got ^ want)}")

    def test_92_latch_census(self):
        # cmp [m],imm8 (80 /7) sites — the tick latch + first-trigger query
        want80 = {0x623EA5, 0x623EB0, 0x623EBB, 0x623F14, 0x623F1F,
                  0x623F2A, 0x66AAB8}
        got80 = self._sites(1, lambda b, i: b[i] == 0x80 and (b[i + 1] & 0xF8) == 0x78)
        self.assertEqual(got80, want80,
                         f"cmp-imm census drift: {sorted(hex(x) for x in got80 ^ want80)}")
        # cmp [m],r8 (38) sites — dead twin + the two latch scan blocks
        want38 = {0x6218EF, 0x6218FA, 0x621905, 0x621910, 0x623E9C, 0x623F0B}
        got38 = self._sites(1, lambda b, i: b[i] == 0x38)
        self.assertEqual(got38, want38,
                         f"cmp-r8 census drift: {sorted(hex(x) for x in got38 ^ want38)}")
        # mov r8,[m] (8A) — FUN_005cdd30's next-event scan
        got8a = self._sites(1, lambda b, i: b[i] == 0x8A)
        self.assertEqual(got8a, {0x5CDDA8},
                         f"mov-r8 census drift: {sorted(hex(x) for x in got8a)}")

    def test_93_raw_cites(self):
        def fo(va):  # .text VA -> file offset (single mapping for this PE)
            return va - 0x401000 + 0x1000
        d = self.data
        # FUN_00623e00: clear of the latch byte
        self.assertEqual(d[fo(0x623E0C):fo(0x623E0C) + 4], bytes.fromhex("c6464e00"))
        # FUN_00621920: record load then events-row movzx
        self.assertEqual(d[fo(0x62196E):fo(0x62196E) + 3], bytes.fromhex("8b4050"))
        self.assertEqual(d[fo(0x621971):fo(0x621971) + 5], bytes.fromhex("0fb6443010"))
        # FUN_005539b0: record load (mov edx,[esi+0x50]) before the queue loop
        self.assertEqual(d[fo(0x553A0C):fo(0x553A0C) + 3], bytes.fromhex("8b5650"))
        # queue-loop movzx (edi base variant)
        self.assertEqual(d[fo(0x553A67):fo(0x553A67) + 5], bytes.fromhex("0fb6440710"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
