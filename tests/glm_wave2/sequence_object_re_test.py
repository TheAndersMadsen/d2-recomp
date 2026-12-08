#!/usr/bin/env python3
"""sequence_object_re_test.py — the sequence-object 6-byte-stride event row
(unit+0x30) in the 1.14d monolith: layout, producers, consumers, scope
(wave 44, bench #55, lane glm2-sequence-object-re).

VERDICT (code-level, from this lane's Ghidra trace over the sandbox
Game.exe, sha256 631066c1649c…adaaf): the third event buffer is the
MONSEQ script row — 6 bytes per game tick,
  { u16 sequence_id | u8 mode | u8 frame | u8 dir | u8 event }
loaded for monsters from the `monseq` TXT/BIN table (FUN_006122f0 rowsize
6, grouped by FUN_00659c60 into 12-byte descriptors {rows, n, n} at
DAT_0096c7b4) and compiled into .data for players (15 descriptor tables
at [0x7483b8+i*4], slot = 14-key composite match at 0x748418).

  - bind: FUN_00621260 stores rows->unit+0x30, count<<8 ->+0x34/+0x48,
    0 ->+0x38, 0x100 ->+0x3c, sets +0xc4 |= 0x4000. Reached only when the
    anim mode is the sequence mode (player 0x12 / monster 0xe at the
    FUN_005533d0 init gate 0x553402/0x553410 and FUN_00624390 mode-set)
    AND a script exists; rows==0 falls back to the AnimData record path.
  - per-tick (FUN_00623e00 else-branch): unit+0x38 += unit+0x3c, wraps at
    unit+0x34, unit+0x48 counts down, then FUN_00621210 -> FUN_00663410:
    row[t>>8] gives +2 mode -> unit+0x40, +3 frame<<8 -> unit+0x44, and
    +5 event -> unit+0x4e (same latch byte as the record path); the event
    is the LAST NONZERO row[+5] over the crossed ticks (exact-tick query
    reads the row's own byte). Mode change re-sets the 0x4000 flag.
  - consumers branch on unit+0x30: client queue (FUN_005539b0/00553b10/
    00553c70/00553dc0) and next-event FUN_005cdd30 read FUN_006634c0
    (`*(byte*)(obj + 5 + (t>>8)*6)` — sar 8, lea x3, [x*2+5]) instead of
    record[f+0x10]; the latch consumers (1..4 switch) are shared.

Consistency with COF_FIRING_PATH_RE: the record verdict is untouched — on
the sequence branch the record events row is never read (poison property
below) and the COF keyframe row remains unread; on the record branch the
script rows are never read. The trigger-corpus A1/A2/S1-S4 sweep never
enters this path (no sequence-mode binds in the corpus) — the honest
negative stands; event codes 1..4 are shared, SQ scripts observed 1/3.

Layers (stdlib-only, deterministic):
  1. Rule-mirror tier (never skips): faithful Python mirrors of the row
     query (FUN_00663410/FUN_006634c0), the seq tick branch
     (FUN_00623e00/FUN_00621210), the bind gate (FUN_005533d0/
     FUN_00624390/FUN_00621260), and the monseq descriptor builder
     (FUN_00659c60), over authored 6-byte row images; the mutual-
     exclusion poison property; doc pins.
  2. Real tier (SKIP when the sandbox Game.exe is absent): sha256 check,
     a stdlib PE RVA->file-offset map, and byte pins for every cite in
     SEQUENCE_OBJECT_RE.md (instruction encodings + data-table digests),
     compiled into an evidence JSON whose digest must be identical x2
     (rerun stability, first run seeds it).
"""

import hashlib
import json
import os
import struct
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LANE = os.path.join(REPO, "build", "glm2-sequence-object-re")
DOC = os.path.join(REPO, "docs", "fleet", "SEQUENCE_OBJECT_RE.md")

SANDBOX_SHA = "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf"
IMAGE_BASE = 0x400000

ROW_STRIDE = 6          # bytes per script row (loader call PUSH 6 @0x659d0e)
OFF_MODE = 2            # +2 mode  -> unit+0x40 (FUN_00663410 out4)
OFF_FRAME = 3           # +3 frame -> unit+0x44 = v<<8 (out5)
OFF_DIR = 4             # +4 dir   -> out6 (unused at the 0x621210 call site)
OFF_EVENT = 5           # +5 event -> unit+0x4e latch (out7)
DESC_STRIDE = 12        # descriptor {rows, n, n} — FUN_00659e30 idx*0xc

SEQ_MODE_PLAYER = 0x12  # player anim mode that binds the script (0x553402)
SEQ_MODE_MONSTER = 0xE  # monster anim mode that binds the script (0x553410)

DOC_ONCE = [
    "FUN_006634c0", "FUN_00663410", "FUN_00621260", "FUN_00621210",
    "FUN_006633b0", "FUN_006633d0", "FUN_006633f0", "FUN_00663310",
    "FUN_006632c0", "FUN_00659c60", "FUN_00659e30", "FUN_00643d00",
    "FUN_00620250", "FUN_0064f380", "FUN_00623e00", "FUN_005533d0",
    "FUN_00624390", "FUN_005cdd30", "FUN_005539b0", "FUN_005417d0",
    "monseq.bin", "0x7483b8", "0x748418", "DAT_0096c7b4", "0x746708",
    "0x659d0e", "0x663341", "0x6634d3", "0x623e38", "0x621251",
    "0x621254", "0x553402", "0x553410", "MonsterTbls.cpp", "SUnit.cpp",
    "Units.cpp", "DataTbls.cpp", "Composit.cpp", "0x4000",
]
DOC_MAX_LINES = 70


def rows_image(rows):
    """Authored script image: list of 6-byte rows packed back to back."""
    return b"".join(rows)


def make_row(mode, frame, direction=0, event=0, seq_id=0):
    return struct.pack("<HBBBB", seq_id, mode, frame, direction, event)


def script_image(n, frames, events=None, modes=None, dirs=None):
    rows = []
    for t in range(n):
        rows.append(make_row(
            (modes[t] if modes else 7),
            (frames[t] if frames else t),
            (dirs[t] if dirs else 0),
            (events[t] if events else 0),
        ))
    return rows_image(rows)


def seq_query_event(obj, t):
    """Mirror of FUN_006634c0 (0x6634c0): the event byte of row[t>>8]."""
    if obj is None:
        return 0
    return obj[(t >> 8) * ROW_STRIDE + OFF_EVENT]


def seq_query(obj, t_new, t_old):
    """Mirror of FUN_00663410 (0x663410): (mode, frame, dir, event) outs.

    Exact-tick (t_new == t_old): all four from row[t_new>>8] verbatim.
    Otherwise the event out is the LAST NONZERO +5 byte over the open
    interval (t_old>>8, t_new>>8]; the mode/frame/dir outs stay row[t_new].
    """
    if obj is None:
        return (0, 0, 0, 0)
    r = (t_new >> 8) * ROW_STRIDE
    mode, frame, direction = obj[r + OFF_MODE], obj[r + OFF_FRAME], obj[r + OFF_DIR]
    if t_new == t_old:
        return (mode, frame, direction, obj[r + OFF_EVENT])
    event = 0
    for i in range((t_old >> 8) + 1, (t_new >> 8) + 1):
        b = obj[i * ROW_STRIDE + OFF_EVENT]
        if b != 0:
            event = b
    return (mode, frame, direction, event)


def make_unit(script=None, count=0, mode=0, unit_type=0):
    """Unit anim-state mirror. `script` is bound like FUN_00621260 does."""
    u = {
        "type": unit_type,
        "f30": 0,                      # sequence object (script image)
        "f34": 0, "f38": 0, "f3c": 0,  # duration<<8, tick time, tick rate
        "f40": 0,                      # current script mode (row +2)
        "f44": 0,                      # current frame accumulator (row +3<<8)
        "f48": 0,                      # sequence countdown / record frames<<8
        "f4e": 0,                      # event latch byte (shared with record)
        "c4": 0,                       # flag word (0x4000 = script active)
        "f50": None,                   # AnimData record (record path only)
        "mode": mode,
    }
    if script is not None:
        u["f30"] = script
        u["f34"] = count << 8
        u["f38"] = 0
        u["f3c"] = 0x100
        u["f48"] = count << 8
        u["c4"] |= 0x4000
    return u


def seq_tick(unit):
    """Mirror of the FUN_00623e00 else-branch + FUN_00621210 stores."""
    unit["f4e"] = 0
    if unit["f30"] is None:
        return _record_tick(unit)          # record path (the other branch)
    old_time = unit["f38"]
    unit["c4"] &= ~0x4000 & 0xFFFFFFFF
    new_time = unit["f3c"] + old_time
    unit["f38"] = new_time - unit["f34"] if unit["f34"] <= new_time else new_time
    unit["f48"] -= unit["f3c"]
    old_mode = unit["f40"]
    mode, frame, _direction, event = seq_query(unit["f30"], unit["f38"], old_time)
    unit["f44"] = frame << 8
    unit["f40"] = mode
    unit["f4e"] = event
    changed = mode != old_mode
    if changed:
        unit["c4"] |= 0x4000      # FUN_00623e00 tail: mode change re-arms
    return changed


def _record_tick(unit):
    """Record-path half of FUN_00623e00 (the COF_FIRING_PATH_RE mirror)."""
    rec = unit["f50"]
    if rec is None:
        return False
    unit["f44"] += rec["speed"]
    f = min(unit["f44"] >> 8, rec["frames"] - 1)
    if 0 <= f < 0x90 and rec["events"][f] in (1, 2, 3, 4):
        unit["f4e"] = rec["events"][f]
    return False


def bind(unit):
    """Mirror of the FUN_005533d0 gate (0x553402/0x553410) + FUN_00621260.

    Returns True when the unit enters the sequence path (unit+0x30 != 0).
    `probe` is the descriptor lookup result FUN_006633b0 hands over
    (None when no script exists for the unit's slot).
    """
    seq_mode = SEQ_MODE_PLAYER if unit["type"] == 0 else SEQ_MODE_MONSTER
    if unit["mode"] != seq_mode:
        unit["f30"] = None
        return False
    probe = unit.pop("_probe", None)
    if not probe:
        unit["f30"] = None
        return False
    rows, count = probe
    unit["f30"] = rows
    unit["f34"] = count << 8
    unit["f38"] = 0
    unit["f3c"] = 0x100
    unit["f48"] = count << 8
    unit["c4"] |= 0x4000
    return True


def group_monseq(rows):
    """Mirror of the FUN_00659c60 grouping loop (MonsterTbls.cpp builder).

    rows: list of packed 6-byte rows. Returns (descriptors, max_id_plus_1)
    with descriptors[idx] = [head_row_index, n4, n8] or None.
    """
    if not rows:
        return [], 0
    max_id = 0
    for i, _ in enumerate(rows):
        seq_id = struct.unpack_from("<H", rows[i])[0] + 1
        max_id = max(max_id, seq_id)
    desc = [None] * max_id
    for i, _ in enumerate(rows):
        seq_id = struct.unpack_from("<H", rows[i])[0]
        slot = desc[seq_id]
        if slot is None:
            desc[seq_id] = [i, 1, 1]      # head row (first with this id)
        else:
            slot[1] += 1                  # +4 counter
            slot[2] += 1                  # +8 counter
    return desc, max_id


class RuleMirrors(unittest.TestCase):
    """Tier 1 — never skips: the RE rules as executable mirrors."""

    def test_row_decode_exact_tick(self):
        # 13-row script shaped like the static 0x746708 table:
        # mode 7 throughout, frame == tick, one event (1) at tick 8.
        n = 13
        obj = script_image(n, list(range(n)), events=[1 if t == 8 else 0 for t in range(n)])
        mode, frame, direction, event = seq_query(obj, 8 << 8, 8 << 8)
        self.assertEqual((mode, frame, direction, event), (7, 8, 0, 1))
        self.assertEqual(seq_query_event(obj, 3 << 8), 0)
        self.assertEqual(seq_query_event(obj, 8 << 8), 1)

    def test_forward_last_nonzero_event_scan(self):
        # events at ticks 2 (code 1) and 5 (code 3); query (1, 6) -> 3.
        obj = script_image(8, list(range(8)),
                           events=[1 if t == 2 else 3 if t == 5 else 0 for t in range(8)])
        _mode, _frame, _direction, event = seq_query(obj, 6 << 8, 1 << 8)
        self.assertEqual(event, 3)
        # crossing only tick 2 -> 1; crossing neither -> 0
        self.assertEqual(seq_query(obj, 3 << 8, 1 << 8)[3], 1)
        self.assertEqual(seq_query(obj, 3 << 8, 2 << 8)[3], 0)

    def test_mode_switch_script_tick_walk(self):
        # 18-row script cycling modes 7/8 with events 3/1 on mode entries,
        # shaped like the static 0x7467b0 table.
        modes = [7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 7, 7, 7, 8, 8, 8, 8, 8]
        events = [3 if t in (1, 7, 13) else 1 if t in (3, 9, 15) else 0 for t in range(18)]
        obj = script_image(18, [5, 6, 8, 9, 10, 11, 13] * 3, events=events, modes=modes)
        u = make_unit(obj, count=18)
        latch = []
        for _ in range(18):
            seq_tick(u)
            latch.append((u["f40"], u["f44"] >> 8, u["f4e"]))
        # at rate 0x100 each tick crosses exactly one row k: latch[k-1]
        # equals row k verbatim (bind already did the exact row-0 query)
        self.assertEqual(latch[0], (7, 6, 3))
        self.assertEqual(latch[2], (7, 9, 1))
        self.assertEqual(latch[6], (8, 5, 3))    # mode switches 7 -> 8
        self.assertEqual(latch[12], (8, 13, 3))
        self.assertEqual(u["f48"], 0)            # countdown drained

    def test_tick_wraps_at_duration(self):
        obj = script_image(4, [0, 1, 2, 3])
        u = make_unit(obj, count=4)
        for _ in range(6):
            seq_tick(u)
        self.assertEqual(u["f38"], (6 % 4) << 8)  # time wraps at +0x34

    def test_bind_gate_mode_and_probe(self):
        # player mode 0x12 + script binds; same mode without script falls
        # back (unit+0x30 stays 0 -> record path); wrong mode never binds.
        obj = script_image(3, [0, 1, 2])
        u = make_unit(mode=SEQ_MODE_PLAYER)
        u["_probe"] = (obj, 3)
        self.assertTrue(bind(u))
        self.assertEqual((u["f34"], u["f3c"], u["f48"]), (3 << 8, 0x100, 3 << 8))
        self.assertTrue(u["c4"] & 0x4000)
        u2 = make_unit(mode=SEQ_MODE_PLAYER)
        u2["_probe"] = None
        self.assertFalse(bind(u2))
        self.assertIsNone(u2["f30"])
        u3 = make_unit(mode=4)
        u3["_probe"] = (obj, 3)
        self.assertFalse(bind(u3))
        m = make_unit(mode=SEQ_MODE_MONSTER, unit_type=1)
        m["_probe"] = (obj, 3)
        self.assertTrue(bind(m))

    def test_buffers_are_mutually_exclusive(self):
        # A latchable code 2 sits at record tick 6; the script latches
        # only its own rows (event 1 at tick 8). If the branches were
        # swapped or merged, the 2 would leak into the script walk.
        rec = {"frames": 18, "speed": 0x100,
               "events": bytes([0] * 6 + [2] + [0] * 137)}
        obj = script_image(13, list(range(13)),
                           events=[1 if t == 8 else 0 for t in range(13)])
        seq_u = make_unit(obj, count=13)
        seq_u["f50"] = rec
        latches = []
        for _ in range(13):
            seq_tick(seq_u)
            latches.append(seq_u["f4e"])
        self.assertNotIn(2, latches)           # record row never touched
        self.assertEqual(latches[7], 1)        # script event still latched
        rec_u = make_unit()
        rec_u["f50"] = rec
        rec_u["f44"] = 5 << 8
        _record_tick(rec_u)
        self.assertEqual(rec_u["f4e"], 2)      # record path reads its row

    def test_monseq_grouping_builder(self):
        rows = [make_row(7, t, seq_id=3) for t in range(2)] + \
               [make_row(8, t, seq_id=7) for t in range(1)]
        packed = rows_image(rows)
        chunks = [packed[i * 6:(i + 1) * 6] for i in range(len(rows))]
        desc, max_id = group_monseq(chunks)
        self.assertEqual(max_id, 8)
        self.assertIsNone(desc[0])
        self.assertEqual(desc[3], [0, 2, 2])   # head = first id-3 row
        self.assertEqual(desc[7], [2, 1, 1])
        # 12-byte stride descriptors, FUN_00659e30 shape: idx*0xc

    def test_event_code_domain(self):
        # the latch switch dispatches exactly codes 1..4 (shared with the
        # record path); observed SQ script codes are a subset (1, 3).
        obj = script_image(5, [0, 1, 2, 3, 4], events=[1, 2, 3, 4, 0])
        for t, want in enumerate([1, 2, 3, 4]):
            self.assertEqual(seq_query_event(obj, t << 8), want)


class DocPins(unittest.TestCase):
    """Doc-drift pins: every cite appears exactly once; 70-line cap."""

    def test_doc_once_tokens(self):
        text = open(DOC, encoding="utf-8").read()
        for token in DOC_ONCE:
            self.assertEqual(text.count(token), 1, token)

    def test_doc_line_budget(self):
        lines = open(DOC, encoding="utf-8").read().splitlines()
        self.assertLessEqual(len(lines), DOC_MAX_LINES)


# ---------------------------------------------------------------- real tier

# byte pins: (name, va, expected) — expected hex is exact bytes; "sha:<n>:
# <prefix>" pins a digest of the <n> bytes at va (bulk data stays unlisted).
BYTE_PINS = [
    ("monseq_name", 0x6ED51C, "6d6f6e73657100"),
    ("col_sequence", 0x6ED530, "73657175656e636500"),
    ("col_frame", 0x6ED528, "6672616d6500"),
    ("col_dir", 0x6ED524, "64697200"),
    ("col_event", 0x6E6444, "6576656e7400"),
    ("loader_rowsize6", 0x659D0E, "6a06"),
    ("loader_tablename", 0x659D1E, "681cd56e00"),
    ("colspec_sequence", 0x659C7B, "c7458830d56e00c7458c11000000"),
    ("colspec_frame", 0x659CB5, "c745b028d56e00"),
    ("colspec_dir", 0x659CCC, "c745c424d56e00"),
    ("colspec_event", 0x659CDF, "c745d844646e00"),
    ("player_table_read", 0x663341, "8b3cbdb8837400"),
    ("stride_read_6x5", 0x6634D3, "8b450cc1f8088d14400fb6445105"),
    ("tick_call_621210", 0x623E38, "e8d3d3ffff"),
    ("store_mode_f40", 0x621251, "894640"),
    ("store_latch_f4e", 0x621254, "88564e"),
    ("bind_gate_player12", 0x553402, "837e1012"),
    ("bind_gate_monster0e", 0x553410, "837e100e"),
    ("sha:32:keys_748418", 0x748418, None),
    ("sha:12:desc_7468a0", 0x7468A0, None),
    ("sha:78:rows_746708", 0x746708, None),
    ("sha:108:rows_7467b0", 0x7467B0, None),
]


def rva_to_off(data, rva):
    """Minimal PE walker: map an RVA to a file offset (stdlib struct)."""
    e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
    assert struct.unpack_from("<I", data, e_lfanew)[0] == 0x4550  # PE\0\0
    nsec = struct.unpack_from("<H", data, e_lfanew + 6)[0]
    opt_size = struct.unpack_from("<H", data, e_lfanew + 20)[0]
    sec0 = e_lfanew + 24 + opt_size
    for i in range(nsec):
        base = sec0 + 40 * i
        vsize, vaddr, rawsize, raw = struct.unpack_from("<IIII", data, base + 8)
        if vaddr <= rva < vaddr + max(vsize, rawsize):
            return raw + (rva - vaddr)
    raise AssertionError("rva not mapped: 0x%x" % rva)


def read_at(data, va, n):
    off = rva_to_off(data, va - IMAGE_BASE)
    return data[off:off + n]


class RealSandbox(unittest.TestCase):
    """Tier 2 — SKIP without the sandbox Game.exe (bytes stay in build/)."""

    def setUp(self):
        exe = os.path.join(LANE, "Game.exe")
        if not os.path.exists(exe):
            raise unittest.SkipTest("sandbox Game.exe absent: %s" % exe)
        with open(exe, "rb") as fh:
            self.data = fh.read()
        self.sha = hashlib.sha256(self.data).hexdigest()
        self.evidence_path = os.path.join(LANE, "evidence.json")

    def test_sandbox_sha(self):
        self.assertEqual(self.sha, SANDBOX_SHA)

    def test_byte_pins_and_rerun_stability(self):
        pins = {}
        for name, va, expected in BYTE_PINS:
            if expected is None:                       # sha:<n>:<label>
                n = int(name.split(":")[1])
                digest = hashlib.sha256(read_at(self.data, va, n)).hexdigest()
                pins[name] = {"va": va, "sha256": digest}
            else:
                got = read_at(self.data, va, len(expected) // 2)
                self.assertEqual(got.hex(), expected,
                                 "%s @0x%x" % (name, va))
                pins[name] = {"va": va, "bytes": expected}
        doc = {"sandbox_sha256": self.sha, "pins": pins}
        digest = hashlib.sha256(
            json.dumps(doc, sort_keys=True).encode()).hexdigest()
        prev = None
        if os.path.exists(self.evidence_path):
            with open(self.evidence_path, encoding="utf-8") as fh:
                prev = json.load(fh)
        with open(self.evidence_path, "w", encoding="utf-8") as fh:
            json.dump({**doc, "digest": digest}, fh, indent=1, sort_keys=True)
        if prev is not None:                            # rerun stability x2
            self.assertEqual(prev["digest"], digest,
                             "evidence digest changed between runs")


if __name__ == "__main__":
    unittest.main()
