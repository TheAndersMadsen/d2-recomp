"""Independent boot-save header/checksum verifier + synthetic regressions
(w15-save-fixture).

Scope (deliberately narrow): the HEADER/CHECKSUM layer of boot-created
initial .d2s saves — 335-byte version 96 files whose body never starts
(0x14F is where the quest block would begin). Checks magic, version,
declared-vs-actual size, the rotate-left checksum, and the fixed header
fields up to 0x34. This is NOT a full save parser and makes no claim that
the game reloads or accepts these saves beyond checksum validity.

Deliberately independent of runtime/src/d2s.c: that module requires a full
765-byte header (d2r_d2s_verify returns ERR_ARG for len < 765), so it cannot
even attempt the 335-byte initial saves. The checksum known-answer below is
the same vector used by runtime/src/d2s_test.c, and the pinned FleetHero
constant is recorded independently in docs/reversing/BOOT_PROGRESS.md.

Existing FleetHero saves are discovered read-only under build/w12-boot/
(override/extend with the FLEET_HERO_D2S env var, os.pathsep-separated).
The checks never open a file for writing; synthetic fixtures live in
memory and per-run summaries under the gitignored build/w15-save-fixture/.

Usage:
    python3 tests/astra_wave15/save_header_test.py          # unittest run
    python3 tests/astra_wave15/save_header_test.py FILE...  # verify saves

Python stdlib only.
"""
import datetime
import hashlib
import json
import os
import random
import sys
import unittest
from pathlib import Path

MAGIC = 0xAA55AA55
VERSION = 96
OFF_MAGIC = 0x00
OFF_VERSION = 0x04
OFF_SIZE = 0x08
OFF_CHECKSUM = 0x0C
OFF_ACTIVE_WEAPON = 0x10
OFF_NAME = 0x14
NAME_LEN = 16
OFF_STATUS = 0x24
OFF_CLASS = 0x28
OFF_LEVEL = 0x2B
OFF_CREATED = 0x2C      # duplicate timestamp as written by the boot-created save
OFF_TIMESTAMP = 0x30
HEADER_PREFIX_LEN = 0x34     # fields interpreted by this verifier end here
INITIAL_SAVE_SIZE = 0x14F    # 335: boot-created initial saves end before quests

# Offsets allowed to differ between two initial saves of the same character
# created by separate runs: checksum field + created/saved timestamps.
VOLATILE_OFFSETS = set(range(0x0C, 0x10)) | set(range(0x2C, 0x34))

# Recorded in build/w12-boot/save-evidence.json and docs/reversing/
# BOOT_PROGRESS.md for the w12-boot frozen run (2026-10-07). Anti-drift pin:
# if a file with this exact hash ever fails these checks, it drifted.
PINNED_FROZEN_FLEET_SHA256 = (
    "05ec5c5e136703bfe39490134228184fa551ba49758da0e66f21fc531ce4a00e")
PINNED_FROZEN_FLEET_CHECKSUM = 0xE952C478

# docs/reversing/D2S.md checksum: sum = rotl32(sum, 1) + byte,
# bytes 0x0C..0x0F read as zero.
def save_checksum(buf):
    total = 0
    for i, b in enumerate(buf):
        if OFF_CHECKSUM <= i < OFF_CHECKSUM + 4:
            b = 0
        total = (((total << 1) & 0xFFFFFFFF) | (total >> 31))
        total = (total + b) & 0xFFFFFFFF
    return total


def save_checksum_fold(buf):
    """Second formulation (64-bit shift, fold the carry back) of the same
    checksum; used to cross-check save_checksum like d2s_test.c does."""
    ref = 0
    for i, b in enumerate(buf):
        v = 0 if OFF_CHECKSUM <= i < OFF_CHECKSUM + 4 else b
        ref = ((ref << 1) & 0xFFFFFFFF) | (ref >> 31)
        ref = (ref + v) & 0xFFFFFFFF
    return ref


def wr32(buf, off, value):
    buf[off:off + 4] = int(value).to_bytes(4, "little")


def rd32(buf, off):
    return int.from_bytes(bytes(buf[off:off + 4]), "little")


def fix_checksum(buf):
    """Recompute and store the checksum in place (bytes)."""
    ck = save_checksum(buf)
    wr32(buf, OFF_CHECKSUM, ck)
    return ck


def verify_initial_save(buf):
    """Verify a boot-created initial save. Returns a dict with:
    ok, problems (list of str), and the parsed header fields."""
    fields = {}
    problems = []
    if len(buf) < HEADER_PREFIX_LEN:
        problems.append("too short for initial-save header: %d bytes" % len(buf))
        return {"ok": False, "problems": problems, "fields": fields}
    fields["length"] = len(buf)
    fields["magic"] = rd32(buf, OFF_MAGIC)
    fields["version"] = rd32(buf, OFF_VERSION)
    fields["declared_size"] = rd32(buf, OFF_SIZE)
    fields["active_weapon"] = rd32(buf, OFF_ACTIVE_WEAPON)
    fields["stored_checksum"] = rd32(buf, OFF_CHECKSUM)
    fields["computed_checksum"] = save_checksum(buf)
    name_raw = bytes(buf[OFF_NAME:OFF_NAME + NAME_LEN])
    fields["name"] = name_raw.split(b"\0", 1)[0].decode("latin-1")
    fields["status"] = buf[OFF_STATUS]
    fields["class"] = buf[OFF_CLASS]
    fields["level"] = buf[OFF_LEVEL]
    fields["created"] = rd32(buf, OFF_CREATED)
    fields["timestamp"] = rd32(buf, OFF_TIMESTAMP)
    if fields["magic"] != MAGIC:
        problems.append("bad magic 0x%08x" % fields["magic"])
    if fields["version"] != VERSION:
        problems.append("unsupported version %d" % fields["version"])
    if fields["declared_size"] != len(buf):
        problems.append("declared size %d != actual %d"
                        % (fields["declared_size"], len(buf)))
    if fields["stored_checksum"] != fields["computed_checksum"]:
        problems.append("stored checksum 0x%08x != computed 0x%08x"
                        % (fields["stored_checksum"], fields["computed_checksum"]))
    return {"ok": not problems, "problems": problems, "fields": fields}


def build_initial_save(name=b"FleetHero", cls=4, level=1, status=0x21,
                       created=0x6AC6783F, active_weapon=0, seed=0,
                       random_tail=True):
    """Synthetic 335-byte version 96 initial save. Layout follows
    docs/reversing/D2S.md plus the observed @0x2C duplicate timestamp;
    every byte the verifier does not interpret is seeded pseudorandom
    (fixed seed -> deterministic) to prove no hidden zero-byte dependence."""
    if len(name) > NAME_LEN:
        raise ValueError("name longer than %d bytes" % NAME_LEN)
    rnd = random.Random(seed)
    buf = bytearray(INITIAL_SAVE_SIZE)
    wr32(buf, OFF_MAGIC, MAGIC)
    wr32(buf, OFF_VERSION, VERSION)
    wr32(buf, OFF_SIZE, INITIAL_SAVE_SIZE)
    wr32(buf, OFF_ACTIVE_WEAPON, active_weapon)
    buf[OFF_NAME:OFF_NAME + len(name)] = name
    buf[OFF_STATUS] = status
    buf[OFF_CLASS] = cls
    buf[OFF_LEVEL] = level
    wr32(buf, OFF_CREATED, created)
    wr32(buf, OFF_TIMESTAMP, created)
    if random_tail:
        tail = bytes(rnd.getrandbits(8) for _ in range(0x34, INITIAL_SAVE_SIZE))
        buf[0x34:] = tail
    fix_checksum(buf)
    return bytes(buf)


def find_hero_saves():
    """Read-only discovery of existing boot-created FleetHero saves."""
    root = Path(__file__).resolve().parents[2]
    found = sorted(root.glob("build/w12-boot/**/FleetHero.d2s"))
    extra = os.environ.get("FLEET_HERO_D2S")
    if extra:
        found.extend(Path(p) for p in extra.split(os.pathsep) if p)
    seen, unique = set(), []
    for p in found:
        r = p.resolve()
        if r not in seen:
            seen.add(r)
            unique.append(r)
    return unique


def sha256(buf):
    return hashlib.sha256(buf).hexdigest()


def write_summary(payload):
    """Best-effort per-run summary under the gitignored build tree; unique
    per-run directory so concurrent runs never share an output path."""
    try:
        stamp = datetime.datetime.now(datetime.timezone.utc)
        out = (Path(__file__).resolve().parents[2] / "build/w15-save-fixture"
               / ("run-%s-%d" % (stamp.strftime("%Y%m%dT%H%M%SZ"), os.getpid())))
        out.mkdir(parents=True, exist_ok=True)
        (out / "summary.json").write_text(json.dumps(payload, indent=2) + "\n")
        return str(out)
    except OSError as exc:
        print("note: summary not written: %s" % exc)
        return None


class ChecksumTests(unittest.TestCase):
    KNOWN_VECTOR = bytes.fromhex("f0fd0a1724313e4b5865727f8c99a6b3c0cddae7")
    KNOWN_ANSWER = 0x0BCF72CF   # same vector as runtime/src/d2s_test.c

    def test_known_answer_both_formulations(self):
        self.assertEqual(save_checksum(self.KNOWN_VECTOR), self.KNOWN_ANSWER)
        self.assertEqual(save_checksum_fold(self.KNOWN_VECTOR), self.KNOWN_ANSWER)
        self.assertEqual(save_checksum(self.KNOWN_VECTOR),
                         save_checksum_fold(self.KNOWN_VECTOR))

    def test_checksum_field_never_contributes(self):
        base = save_checksum(self.KNOWN_VECTOR)
        for off in range(OFF_CHECKSUM, OFF_CHECKSUM + 4):
            for value in range(256):
                buf = bytearray(self.KNOWN_VECTOR)
                buf[off] = value
                self.assertEqual(save_checksum(buf), base,
                                 "byte %d = 0x%02x changed the checksum"
                                 % (off, value))

    def test_rotate_wraparound(self):
        # 0xFF bytes force the carry to wrap out of bit 31 every step; both
        # formulations must agree on arbitrary lengths.
        for n in (1, 4, 31, 32, 33, 100):
            buf = b"\xff" * n
            self.assertEqual(save_checksum(buf), save_checksum_fold(buf))

    def test_empty_buffer(self):
        self.assertEqual(save_checksum(b""), 0)
        self.assertEqual(save_checksum_fold(b""), 0)


class InitialSaveTests(unittest.TestCase):
    def test_build_and_verify_variants(self):
        fixtures = []
        for seed in range(4):
            fixtures.append(build_initial_save(seed=seed))
        for cls in range(7):
            fixtures.append(build_initial_save(cls=cls, seed=100 + cls))
        fixtures.append(build_initial_save(name=b"A" * 16, seed=200))
        fixtures.append(build_initial_save(name=b"X", level=99, status=0x20,
                                           seed=201))
        fixtures.append(build_initial_save(active_weapon=3, seed=202))
        for buf in fixtures:
            res = verify_initial_save(buf)
            self.assertTrue(res["ok"], res["problems"])
            self.assertEqual(res["fields"]["length"], INITIAL_SAVE_SIZE)
            self.assertEqual(res["fields"]["declared_size"], INITIAL_SAVE_SIZE)
            self.assertEqual(res["fields"]["version"], VERSION)
        res = verify_initial_save(fixtures[0])
        self.assertEqual(res["fields"]["name"], "FleetHero")
        self.assertEqual(res["fields"]["class"], 4)
        self.assertEqual(res["fields"]["level"], 1)
        self.assertEqual(res["fields"]["status"], 0x21)
        self.assertEqual(res["fields"]["created"], 0x6AC6783F)
        self.assertEqual(res["fields"]["timestamp"], 0x6AC6783F)

    def test_every_single_bit_flip_detected(self):
        buf = bytearray(build_initial_save(seed=7))
        base_checksum = rd32(buf, OFF_CHECKSUM)
        flips = 0
        for off in range(len(buf)):
            for bit in range(8):
                mutated = bytearray(buf)
                mutated[off] ^= 1 << bit
                res = verify_initial_save(mutated)
                self.assertFalse(res["ok"],
                                 "bit %d of offset 0x%02x undetected"
                                 % (bit, off))
                flips += 1
        self.assertEqual(flips, INITIAL_SAVE_SIZE * 8)
        # untouched copy still verifies
        self.assertTrue(verify_initial_save(buf)["ok"])
        self.assertEqual(rd32(buf, OFF_CHECKSUM), base_checksum)

    def test_fix_checksum_field_damage_restores_exactly(self):
        # case (a): only the stored checksum was damaged; recomputing
        # reproduces the exact original bytes.
        original = build_initial_save(seed=9)
        damaged = bytearray(original)
        wr32(damaged, OFF_CHECKSUM, rd32(damaged, OFF_CHECKSUM) ^ 0xA5)
        self.assertNotEqual(bytes(damaged), original)
        self.assertFalse(verify_initial_save(damaged)["ok"])
        fix_checksum(damaged)
        self.assertEqual(bytes(damaged), original, "fix did not restore")
        self.assertTrue(verify_initial_save(damaged)["ok"])
        again = bytearray(damaged)
        fix_checksum(again)
        self.assertEqual(bytes(again), original, "fix not idempotent")

    def test_fix_body_damage_converges(self):
        # case (b): a damaged body byte can't be undone; fixing yields a
        # self-consistent file that differs from the original only in the
        # stored checksum field, and re-fixing changes nothing further.
        original = build_initial_save(seed=10)
        damaged = bytearray(original)
        damaged[0x50] ^= 0xA5
        self.assertFalse(verify_initial_save(damaged)["ok"])
        fix_checksum(damaged)
        res = verify_initial_save(damaged)
        self.assertTrue(res["ok"], res["problems"])
        diffs = {off for off in range(INITIAL_SAVE_SIZE)
                 if damaged[off] != original[off]}
        # the body damage itself plus the rewritten checksum field
        self.assertEqual(diffs - {0x50}, diffs & set(range(0x0C, 0x10)),
                         "unexpected extra diffs: %s"
                         % sorted(map(hex, diffs - {0x50})))
        self.assertIn(0x50, diffs)
        again = bytearray(damaged)
        fix_checksum(again)
        self.assertEqual(bytes(again), bytes(damaged), "fix not stable")

    def test_stored_checksum_tamper_detected(self):
        buf = bytearray(build_initial_save(seed=11))
        for value in (0, 0xFFFFFFFF, rd32(buf, OFF_CHECKSUM) ^ 1):
            tampered = bytearray(buf)
            wr32(tampered, OFF_CHECKSUM, value)
            res = verify_initial_save(tampered)
            self.assertFalse(res["ok"])
            self.assertTrue(any("checksum" in p for p in res["problems"]))

    def test_size_field_mismatch_detected(self):
        for declared in (INITIAL_SAVE_SIZE - 1, INITIAL_SAVE_SIZE + 1, 0):
            buf = bytearray(build_initial_save(seed=13))
            wr32(buf, OFF_SIZE, declared)
            fix_checksum(buf)   # checksum now consistent; size still wrong
            res = verify_initial_save(buf)
            self.assertFalse(res["ok"])
            self.assertTrue(any("declared size" in p for p in res["problems"]))

    def test_magic_and_version_detected(self):
        buf = bytearray(build_initial_save(seed=15))
        wr32(buf, OFF_MAGIC, MAGIC ^ 0xFF)
        fix_checksum(buf)
        res = verify_initial_save(buf)
        self.assertFalse(res["ok"])
        self.assertTrue(any("magic" in p for p in res["problems"]))

        buf = bytearray(build_initial_save(seed=16))
        wr32(buf, OFF_VERSION, 95)
        fix_checksum(buf)
        res = verify_initial_save(buf)
        self.assertFalse(res["ok"])
        self.assertTrue(any("version" in p for p in res["problems"]))

    def test_truncated_and_extended_detected(self):
        buf = build_initial_save(seed=17)
        res = verify_initial_save(buf[:-1])
        self.assertFalse(res["ok"])   # declared 335 != actual 334
        res = verify_initial_save(buf + b"\0")
        self.assertFalse(res["ok"])   # declared 335 != actual 336
        res = verify_initial_save(b"\x55\xaa\x55\xaa")
        self.assertFalse(res["ok"])
        self.assertEqual(res["fields"], {})

    def test_nonzero_fillers_verified(self):
        # The seeded random tail already exercises this; pin it explicitly:
        # a fixture whose tail is entirely 0xFF must verify like any other.
        buf = bytearray(build_initial_save(seed=19, random_tail=False))
        for off in range(0x34, INITIAL_SAVE_SIZE):
            buf[off] = 0xFF
        fix_checksum(buf)
        self.assertTrue(verify_initial_save(buf)["ok"])


class FleetHeroTests(unittest.TestCase):
    def setUp(self):
        self.paths = find_hero_saves()
        self.hashes_before = {p: sha256(p.read_bytes()) for p in self.paths}

    def tearDown(self):
        # read-only guarantee: bytes unchanged across every check in this class
        for p, digest in self.hashes_before.items():
            self.assertEqual(sha256(p.read_bytes()), digest,
                             "%s changed during the test run" % p)

    def test_hero_files_verify_if_present(self):
        if not self.paths:
            self.skipTest("no existing FleetHero.d2s under build/w12-boot "
                          "(or FLEET_HERO_D2S); synthetic checks still ran")
        findings = []
        for path in self.paths:
            res = verify_initial_save(path.read_bytes())
            self.assertTrue(res["ok"], "%s: %s" % (path, res["problems"]))
            f = res["fields"]
            self.assertEqual(f["length"], INITIAL_SAVE_SIZE)
            self.assertEqual(f["name"], "FleetHero")
            self.assertEqual(f["class"], 4)      # Barbarian
            self.assertEqual(f["level"], 1)
            self.assertEqual(f["status"], 0x21)  # expansion bit set
            findings.append({"path": str(path), "sha256": sha256(path.read_bytes()),
                             **f})

    def test_pinned_frozen_file_matches_recorded_checksum(self):
        pinned = [p for p in self.paths
                  if sha256(p.read_bytes()) == PINNED_FROZEN_FLEET_SHA256]
        if not pinned:
            self.skipTest("pinned frozen FleetHero.d2s (%s...) not present"
                          % PINNED_FROZEN_FLEET_SHA256[:12])
        res = verify_initial_save(pinned[0].read_bytes())
        self.assertTrue(res["ok"])
        self.assertEqual(res["fields"]["stored_checksum"],
                         PINNED_FROZEN_FLEET_CHECKSUM)
        self.assertEqual(res["fields"]["computed_checksum"],
                         PINNED_FROZEN_FLEET_CHECKSUM)

    def test_repeat_runs_differ_only_in_volatile_fields(self):
        if len(self.paths) < 2:
            self.skipTest("need >=2 FleetHero saves to compare")
        datas = [p.read_bytes() for p in self.paths]
        for i in range(len(datas)):
            for j in range(i + 1, len(datas)):
                diffs = {off for off in range(INITIAL_SAVE_SIZE)
                         if datas[i][off] != datas[j][off]}
                strays = diffs - VOLATILE_OFFSETS
                self.assertFalse(strays,
                                 "files %d/%d differ outside volatile fields "
                                 "at %s" % (i, j, sorted(map(hex, strays))))
                self.assertTrue(diffs & set(range(0x0C, 0x10)),
                                "repeat runs should differ in checksum field")


def _cli(paths):
    """Verify the given files read-only; JSON per file on stdout."""
    ok = True
    for raw in paths:
        path = Path(raw)
        try:
            data = path.read_bytes()
        except OSError as exc:
            print(json.dumps({"path": str(path), "ok": False,
                              "problems": [str(exc)]}))
            ok = False
            continue
        res = verify_initial_save(data)
        res["path"] = str(path)
        res["sha256"] = sha256(data)
        print(json.dumps(res, indent=2))
        ok = ok and res["ok"]
    return 0 if ok else 1


if __name__ == "__main__":
    flags = [a for a in sys.argv[1:] if a.startswith("-")]
    paths = [a for a in sys.argv[1:] if not a.startswith("-")]
    if paths:
        sys.exit(_cli(paths))
    result = unittest.main(argv=[sys.argv[0]] + flags, verbosity=2,
                           exit=False).result
    summary = {
        "tests_run": result.testsRun,
        "failures": [str(f) for f, _ in result.failures],
        "errors": [str(e) for e, _ in result.errors],
        "skipped": [str(s) for s, _ in result.skipped],
    }
    write_summary(summary)
    sys.exit(0 if result.wasSuccessful() else 1)
