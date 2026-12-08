#!/usr/bin/env python3
"""WAV stratum resweep census suite (wave 44 bench #21, glm2-wav-stratum-resweep).

Re-runs the asset decode census over the newly reachable WAV stratum:
tools/mpq.py landed the huffman(0x01)+ADPCM(0x40/0x80) chained
decompressor (bench #20, MPQ_CHAIN_LIFT.md), so every .wav in the
installer-built audio archives now decodes through the fleet's standard
reader. Mission scope (bench brief): d2sfx + d2xtalk + d2speech + d2music
(4,402 .wav entries, ~1.28 GB decompressed).

Conventions (asset_sweep_full / wav_roundtrip prior art, READ-ONLY use):
  - decode success = tools/wav_roundtrip.py interpret() (the RIFF parser +
    the C-mirroring decoder: same chunk selection, same error buckets)
  - identity per file = size + sha256 + CRC32 + FNV-1a-64 (fleet FNV)
  - (attributes) CRC32 cross-check, classified PER ARCHIVE: installer-built
    tables are stale or zero (wav-roundtrip's honest negative) — the census
    never treats them as an oracle, only reports fresh/stale/na
  - roundtrip byte-parity spot tier: stratified deterministic stride
    sample, bar >= 60 files, byte-parity expected 100% (WAV_ROUNDTRIP.md)

Real game bytes NEVER leave build/: the driver first copies the archives
into build/glm2-wav-stratum-resweep/sandbox/ with `cp --reflink=always`
(CoW, no second physical copy) and reads ONLY from there. Tracked files
carry hashes/counts/verdicts only.

Suite layout:
  Tier A (always, authored fixtures, no game bytes): classification and
      sampling logic, attrs-status rules, WAV fixture decode+roundtrip
      wiring through tools/wav_roundtrip.py, named error buckets.
  Tier B (SKIP when the census evidence is absent): validates the landed
      census — live-vs-state listing counts, every failure classified with
      a named root cause, spot-tier bar + 100% parity, attrs status per
      archive, live spot recheck, two-run stability.

Driver (offline, resume-capable; NOT run by the unittest):
  python3 tests/glm_wave2/wav_stratum_resweep_test.py census \
      [--tag run-001] [--state PATH] [--wall-budget-seconds N] \
      [--archives d2sfx,d2xtalk,d2speech,d2music] [--spot-per-archive 20]

Run:  python3 tests/glm_wave2/wav_stratum_resweep_test.py [-v]
SKIP convention: absent sandbox/census evidence -> Tier B SKIPs, never FAILs.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import time
import unittest
import zlib

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, REPO)

from tools import mpq  # noqa: E402  (the landed chain reader, read-only use)
from tools import wav_roundtrip as wr  # noqa: E402  (RIFF parser + decoder)

LANE = "glm2-wav-stratum-resweep"
BUILD = os.path.join(REPO, "build", LANE)
SANDBOX = os.path.join(BUILD, "sandbox")
MPQ_DIR = os.path.join(REPO, "priv", "game", "1.14d")

# Mission archives (bench brief) in fixed order = the census table order.
MISSION_ARCHIVES = ("d2sfx", "d2xtalk", "d2speech", "d2music")

SPOT_PER_ARCHIVE = 20    # stratified stride sample -> 80 picks by default
SPOT_BAR = 60            # mission bar: >= 60-file roundtrip spot tier
MAX_SPOT_RECHECK_BYTES = 4 << 20  # live-recheck guard per file (suite only)


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


# ---------------------------------------------------------------------------
# Census core (shared by the driver and the suite)
# ---------------------------------------------------------------------------

def ensure_sandbox(archive_key: str) -> str:
    """CoW-copy priv/game/1.14d/<key>.mpq into the lane sandbox (idempotent).

    Per FLEET.md 5c: `cp --reflink=always` is instant and physically cheap
    on the project volume; the census never opens the original tree.
    """
    os.makedirs(SANDBOX, exist_ok=True)
    src = os.path.join(MPQ_DIR, archive_key + ".mpq")
    dst = os.path.join(SANDBOX, archive_key + ".mpq")
    if not os.path.isfile(src):
        raise FileNotFoundError(f"archive absent: {src}")
    if os.path.isfile(dst) and os.path.getsize(dst) == os.path.getsize(src):
        return dst
    r = subprocess.run(["cp", "--reflink=always", src, dst],
                       capture_output=True, text=True)
    if r.returncode != 0:
        print(f"[{LANE}] reflink copy failed ({r.stderr.strip()}); "
              f"falling back to shutil.copyfile", flush=True)
        shutil.copyfile(src, dst)
    return dst


def open_sandbox(archive_key: str) -> tuple[mpq.MpqArchive, object]:
    """CoW-open priv/game/1.14d/<key>.mpq from the lane sandbox.

    Per FLEET.md 5c: `cp --reflink=always` is instant and physically cheap
    on the project volume; the census never opens the original tree.
    Returns (archive, fh); the reader slurps the bytes, so the CALLER owns
    fh and must close it.
    """
    path = ensure_sandbox(archive_key)
    fh = open(path, "rb")
    return mpq.MpqArchive(fh, archive_key), fh


def list_wavs(a: mpq.MpqArchive) -> list[dict]:
    """Every named .wav entry: name, block slot, sizes, flags (deterministic)."""
    rows = []
    for name, block in a.files():
        if not name.lower().endswith(".wav"):
            continue
        rows.append({"n": name, "bi": block.index, "sz": block.fsize,
                     "csize": block.csize,
                     "flags": mpq.flags_to_str(block.flags)})
    rows.sort(key=lambda r: r["n"])
    return rows


def stride(items: list, want: int) -> list:
    """Deterministic stride sample (chain-lift convention)."""
    if len(items) <= want:
        return list(items)
    step = len(items) / want
    return [items[int(i * step)] for i in range(want)]


def spot_picks(listings: dict[str, list], per_archive: int) -> set:
    """Stratified deterministic spot picks across archives: {(archive, name)}."""
    picks = set()
    for key in MISSION_ARCHIVES:
        if key not in listings:
            continue
        for row in stride(listings[key], per_archive):
            picks.add((key, row["n"]))
    return picks


def decode_row(a: mpq.MpqArchive, attrs, row: dict, full_roundtrip: bool) -> dict:
    """Decode one listed entry in memory: identity + decode verdict
    (+ full parse/interpret/re-serialize byte-parity when it is a spot
    pick). Never raises; failures carry named root causes."""
    rec = dict(row)
    rec.update({"sha256": None, "fnv": None, "crc32": None,
                "ship_crc32": None, "crc_status": None,
                "verdict": "", "cause": "", "secs": 0.0,
                "rate": None, "ch": None, "tag": None, "bits": None,
                "frames": None, "spot": full_roundtrip,
                "rt_verdict": None, "rt_cause": None, "samples_fnv": None})
    t0 = time.monotonic()
    try:
        data = a.read_block(a.blocks[row["bi"]], row["n"])
    except (mpq.MpqError, NotImplementedError) as exc:
        rec["verdict"] = "EXTRACT_ERR"
        rec["cause"] = f"extract: {exc}"
        rec["secs"] = round(time.monotonic() - t0, 3)
        return rec
    rec["secs"] = round(time.monotonic() - t0, 3)
    rec["sha256"] = sha256(data)
    rec["fnv"] = f"{wr.fnv1a64(data):016X}"
    rec["crc32"] = zlib.crc32(data) & 0xFFFFFFFF
    if attrs is not None:
        expect = attrs.crc_of(row["bi"])
        if expect:  # zero entry = Blizzard's "not set" (no oracle)
            rec["ship_crc32"] = expect
            rec["crc_status"] = "ok" if expect == rec["crc32"] else "MISMATCH"
    it = wr.interpret(data)
    if it.error is not None:
        rec["verdict"] = "DECODE_REJECT"
        rec["cause"] = f"runtime rejects: D2R_WAV_ERR_{it.error}"
        return rec
    rec["verdict"] = "DECODE_OK"
    rec.update({"rate": it.sample_rate, "ch": it.channels,
                "tag": it.src_tag, "bits": it.src_bits,
                "frames": it.frame_count})
    if full_roundtrip:
        rt = wr.roundtrip_bytes(data, row["n"])
        rec["rt_verdict"] = rt["verdict"]
        rec["rt_cause"] = rt.get("root_cause", "")
        if rt["verdict"] in ("EXACT", "IMA_DECODE_TIER"):
            rec["samples_fnv"] = rt.get("samples_fnv1a64")
    return rec


def classify_failure(rec: dict) -> str:
    """Named failure class for a non-DECODE_OK row (root causes come from
    the landed tool's own vocabulary: D2R_WAV_ERR_* buckets and the
    reader's MpqError/NotImplementedError messages)."""
    if rec["verdict"] == "EXTRACT_ERR":
        return "extract-error"
    if rec["verdict"] == "DECODE_REJECT":
        return "decode-reject:" + rec["cause"].rsplit("D2R_WAV_ERR_", 1)[-1]
    if rec.get("rt_verdict") == "BYTE_DIFF":
        return "roundtrip-byte-diff"
    if rec.get("rt_verdict") in ("PARSE_REJECT", "DECODE_REJECT"):
        return "roundtrip-reject"
    return "none"


def classify_attrs(table_present: bool, checked: int, ok: int,
                   mismatch: int) -> str:
    """Per-archive (attributes) status. Installer-built tables are stale
    or zero-filled: never an oracle, only a reportable cross-check."""
    if not table_present:
        return "na-absent"
    if checked == 0:
        return "na-zero"
    return "fresh" if mismatch == 0 else "stale"


def identity_digest(rows: list[dict]) -> str:
    """Stable fingerprint of a full census pass: sha256 over the sorted
    per-file identity lines (name, size, fnv, sha256, verdict)."""
    lines = sorted(
        f"{r['n']}\t{r['sz']}\t{r['fnv']}\t{r['sha256']}\t{r['verdict']}"
        for r in rows)
    return sha256("\n".join(lines).encode())


# ---------------------------------------------------------------------------
# Driver (offline census; run explicitly, never by the unittest)
# ---------------------------------------------------------------------------

def census_main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(prog="wav_stratum_resweep_test.py census")
    ap.add_argument("--tag", default=time.strftime("run-%Y%m%d-%H%M%S"))
    ap.add_argument("--state", default=os.path.join(BUILD, "state.json"))
    ap.add_argument("--wall-budget-seconds", type=float, default=7200.0)
    ap.add_argument("--archives", default=",".join(MISSION_ARCHIVES))
    ap.add_argument("--spot-per-archive", type=int, default=SPOT_PER_ARCHIVE)
    ap.add_argument("--fresh", action="store_true",
                    help="ignore any existing state file (fresh pass)")
    args = ap.parse_args(argv)

    wanted = tuple(args.archives.split(","))
    unknown = [k for k in wanted if k not in MISSION_ARCHIVES]
    if unknown:
        # extra archives are allowed (e.g. a documented addendum) as long
        # as the mission set stays a prefix of the run
        for k in unknown:
            print(f"[{LANE}] NOTE: archive {k!r} is outside the mission "
                  f"set {MISSION_ARCHIVES}")
    os.makedirs(BUILD, exist_ok=True)
    state_path = args.state
    if args.fresh and os.path.isfile(state_path):
        os.remove(state_path)
    state = {"version": 1, "tag": args.tag,
             "archives": {k: {"rows": [], "listed": False}
                          for k in wanted}}
    if os.path.isfile(state_path):
        try:
            with open(state_path) as fh:
                loaded = json.load(fh)
            if loaded.get("version") == 1:
                state = loaded
                print(f"[{LANE}] resume: loaded {state_path}")
        except (OSError, ValueError):
            pass
    for k in wanted:
        state["archives"].setdefault(k, {"rows": [], "listed": False})

    started = time.monotonic()
    picks = set()
    listings: dict[str, list] = {}
    for key in wanted:
        arc_state = state["archives"][key]
        a, fh = open_sandbox(key)
        rows = list_wavs(a)
        fh.close()
        listings[key] = rows
        if not arc_state["listed"]:
            arc_state["rows"] = [dict(r) for r in rows]
            arc_state["listed"] = True
            print(f"[{LANE}] {key}: listed {len(rows)} wav entries", flush=True)
        picks |= {(key, r["n"]) for r in stride(rows, args.spot_per_archive)}
        _save_state(state_path, state)
        del a

    attrs_info: dict[str, dict] = state.setdefault("attrs_info", {})
    for key in wanted:
        arc_state = state["archives"][key]
        done = [r for r in arc_state["rows"] if r.get("verdict")]
        todo = [r for r in arc_state["rows"] if not r.get("verdict")]
        if not todo:
            print(f"[{LANE}] {key}: decode already complete "
                  f"({len(done)} rows)")
            continue
        fh = open(os.path.join(SANDBOX, key + ".mpq"), "rb")
        a = mpq.MpqArchive(fh, key)
        attrs = a.attributes()
        err = a.attributes_error()
        attrs_info[key] = {
            "table": attrs.describe() if attrs else
                     (f"unreadable ({err})" if err else "absent"),
            "present": attrs is not None,
        }
        print(f"[{LANE}] {key}: (attributes) {attrs_info[key]['table']}; "
              f"decoding {len(todo)} file(s)", flush=True)
        for i, row in enumerate(arc_state["rows"]):
            if row.get("verdict"):
                continue
            if time.monotonic() - started > args.wall_budget_seconds:
                print(f"[{LANE}] wall budget hit; state saved (rerun to "
                      f"resume)", flush=True)
                _save_state(state_path, state)
                return 3
            rec = decode_row(a, attrs, row, (key, row["n"]) in picks)
            arc_state["rows"][i] = rec
            if (i + 1) % 200 == 0:
                _save_state(state_path, state)
                ok = sum(1 for r in arc_state["rows"] if
                         r.get("verdict") == "DECODE_OK")
                print(f"[{LANE}] {key}: {i + 1}/{len(arc_state['rows'])} "
                      f"decoded ({ok} OK)", flush=True)
        _save_state(state_path, state)
        print(f"[{LANE}] {key}: decode pass complete", flush=True)
        del a
        fh.close()

    summary = _summarize(state, attrs_info, picks, started, args)
    _write_reports(summary, args)
    _save_state(state_path, state)
    print(f"[{LANE}] census {args.tag}: " + summary["headline"], flush=True)
    print(f"[{LANE}] identity digest: {summary['identity_digest']}",
          flush=True)
    return 0


def _save_state(path: str, state: dict) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    tmp = path + ".tmp"
    with open(tmp, "w") as fh:
        json.dump(state, fh)
    os.replace(tmp, path)


def _summarize(state: dict, attrs_info: dict, picks: set, started: float,
               args) -> dict:
    archives = {}
    tot = {"wavs": 0, "decode_ok": 0, "decode_reject": 0, "extract_err": 0}
    spot_tot = {"n": 0, "exact": 0, "ima": 0, "byte_diff": 0, "reject": 0}
    failures = []
    all_rows = []
    for key in wanted_keys(args):
        rows = state["archives"][key]["rows"]
        all_rows.extend((key, r) for r in rows)
        agg = {"wavs": len(rows), "decode_ok": 0, "decode_reject": 0,
               "extract_err": 0, "classes": {}, "attrs_checked": 0,
               "attrs_ok": 0, "attrs_mismatch": 0, "attrs_status": "na-absent",
               "spot": {"n": 0, "exact": 0, "ima": 0, "byte_diff": 0,
                        "reject": 0}}
        for r in rows:
            if r["verdict"] == "DECODE_OK":
                agg["decode_ok"] += 1
            elif r["verdict"] == "DECODE_REJECT":
                agg["decode_reject"] += 1
            else:
                agg["extract_err"] += 1
            if r["crc_status"] is not None:
                agg["attrs_checked"] += 1
                agg["attrs_ok" if r["crc_status"] == "ok"
                    else "attrs_mismatch"] += 1
            if r.get("spot"):
                agg["spot"]["n"] += 1
                v = r.get("rt_verdict")
                if v == "EXACT":
                    agg["spot"]["exact"] += 1
                elif v == "IMA_DECODE_TIER":
                    agg["spot"]["ima"] += 1
                elif v == "BYTE_DIFF":
                    agg["spot"]["byte_diff"] += 1
                else:
                    agg["spot"]["reject"] += 1
            if r["verdict"] != "DECODE_OK" or \
                    r.get("rt_verdict") not in (None, "EXACT",
                                                "IMA_DECODE_TIER"):
                failures.append({"archive": key, "name": r["n"],
                                 "verdict": r["verdict"],
                                 "class": classify_failure(r),
                                 "cause": r["cause"] or r.get("rt_cause", "")})
        info = attrs_info.get(key, {"present": False, "table": "absent"})
        agg["attrs_table"] = info["table"]
        agg["attrs_status"] = classify_attrs(
            info["present"], agg["attrs_checked"], agg["attrs_ok"],
            agg["attrs_mismatch"])
        for part in ("wavs", "decode_ok", "decode_reject", "extract_err"):
            tot[part] += agg[part]
        for part in ("n", "exact", "ima", "byte_diff", "reject"):
            spot_tot[part] += agg["spot"][part]
        archives[key] = agg
    return {
        "tag": args.tag,
        "archives": archives,
        "totals": tot,
        "spot": spot_tot,
        "failures": failures,
        "identity_digest": identity_digest(
            [r for _k, r in all_rows]),
        "elapsed_seconds": round(time.monotonic() - started, 1),
        "spot_per_archive": args.spot_per_archive,
        "headline": (f"wavs={tot['wavs']} decode_ok={tot['decode_ok']} "
                     f"decode_reject={tot['decode_reject']} "
                     f"extract_err={tot['extract_err']} | spot n="
                     f"{spot_tot['n']} exact={spot_tot['exact']} ima="
                     f"{spot_tot['ima']} byte_diff={spot_tot['byte_diff']} "
                     f"reject={spot_tot['reject']}"),
    }


def wanted_keys(args) -> tuple:
    return tuple(args.archives.split(","))


def _write_reports(summary: dict, args) -> None:
    census_json = os.path.join(BUILD, f"census-{args.tag}.json")
    with open(census_json, "w") as fh:
        json.dump(summary, fh, indent=1)
    with open(os.path.join(BUILD, "runs.jsonl"), "a") as fh:
        fh.write(json.dumps({
            "tag": summary["tag"],
            "digest": summary["identity_digest"],
            "totals": summary["totals"],
            "spot": summary["spot"],
            "archives": {k: {kk: vv for kk, vv in a.items()
                             if kk != "classes"}
                         for k, a in summary["archives"].items()},
        }) + "\n")
    md = os.path.join(BUILD, f"census-{args.tag}.md")
    with open(md, "w") as fh:
        fh.write(f"# WAV stratum census — {summary['tag']}\n\n")
        fh.write(f"- {summary['headline']}\n")
        fh.write(f"- identity digest: `{summary['identity_digest']}`\n\n")
        fh.write("| archive | wavs | decode-ok | decode-reject | "
                 "extract-err | attrs | crc-ok | crc-bad | spot-n | "
                 "spot-exact | spot-ima |\n")
        fh.write("|---|---|---|---|---|---|---|---|---|---|---|\n")
        for key, agg in summary["archives"].items():
            fh.write(f"| {key} | {agg['wavs']} | {agg['decode_ok']} | "
                     f"{agg['decode_reject']} | {agg['extract_err']} | "
                     f"{agg['attrs_status']} | {agg['attrs_ok']} | "
                     f"{agg['attrs_mismatch']} | {agg['spot']['n']} | "
                     f"{agg['spot']['exact']} | {agg['spot']['ima']} |\n")
        fh.write("\n## Failures (named root causes)\n\n")
        if not summary["failures"]:
            fh.write("none\n")
        for f in summary["failures"]:
            fh.write(f"- {f['archive']}:{f['name']} — {f['class']} — "
                     f"{f['cause'][:160]}\n")
    print(f"[{LANE}] wrote {os.path.relpath(census_json, REPO)} and "
          f"{os.path.relpath(md, REPO)}", flush=True)


# ---------------------------------------------------------------------------
# Tier A: authored fixtures (always run)
# ---------------------------------------------------------------------------

def pcm_wav(rate: int = 22050, channels: int = 1, bits: int = 16,
            frames: int = 100, extra_chunks: bool = False) -> bytes:
    """Authored minimal PCM WAVE (optionally with LIST + odd 'cue ' chunk)."""
    samples = [((i * 37) % 255) - 128 for i in range(frames * channels)]
    if bits == 16:
        data = struct.pack("<%dh" % len(samples), *samples)
    else:
        data = bytes((s + 128) & 0xFF for s in samples)
    fmt = struct.pack("<HHIIHH", 1, channels, rate,
                      rate * channels * bits // 8, channels * bits // 8, bits)
    body = b"WAVE" + b"fmt " + struct.pack("<I", len(fmt)) + fmt \
        + b"data" + struct.pack("<I", len(data)) + data
    if extra_chunks:
        info = b"INFOISFT" + struct.pack("<I", 6) + b"openc" + b"\x00"
        body += b"LIST" + struct.pack("<I", len(info)) + info
        cue = struct.pack("<IIII", 0, 0, 0, 0) + b"\x00"  # odd size (17)
        body += b"cue " + struct.pack("<I", len(cue)) + cue
    return b"RIFF" + struct.pack("<I", len(body)) + body


class TierAFixtures(unittest.TestCase):
    """Authored-fixture contracts: census wiring + classification rules."""

    def test_mission_archives(self):
        self.assertEqual(MISSION_ARCHIVES,
                         ("d2sfx", "d2xtalk", "d2speech", "d2music"))

    def test_spot_bar(self):
        self.assertGreaterEqual(SPOT_BAR, 60)
        self.assertGreaterEqual(SPOT_PER_ARCHIVE * len(MISSION_ARCHIVES),
                                SPOT_BAR)

    def test_authored_wav_decodes_and_roundtrips_exact(self):
        data = pcm_wav(extra_chunks=True)
        it = wr.interpret(data)
        self.assertIsNone(it.error)
        self.assertEqual((it.sample_rate, it.channels, it.src_tag,
                          it.src_bits), (22050, 1, 1, 16))
        self.assertEqual(it.frame_count, 100)
        rec = decode_row(_FakeArchive(data), None,
                         {"n": "t.wav", "bi": 0, "sz": len(data),
                          "csize": len(data), "flags": "EXISTS"},
                         full_roundtrip=True)
        self.assertEqual(rec["verdict"], "DECODE_OK")
        self.assertEqual(rec["rt_verdict"], "EXACT")
        self.assertEqual(rec["crc32"], zlib.crc32(data))
        self.assertEqual(rec["fnv"], f"{wr.fnv1a64(data):016X}")

    def test_authored_negatives_classified(self):
        cases = [
            (b"NOTRIFF" + b"\x00" * 32, "decode-reject:FORMAT"),
            (pcm_wav()[:20], "decode-reject:TRUNCATED"),   # fmt cut short
            (pcm_wav(rate=0), "decode-reject:CORRUPT"),
        ]
        for blob, want_class in cases:
            rec = decode_row(_FakeArchive(blob), None,
                             {"n": "t.wav", "bi": 0, "sz": len(blob),
                              "csize": len(blob), "flags": "EXISTS"},
                             full_roundtrip=False)
            self.assertEqual(rec["verdict"], "DECODE_REJECT", blob[:8])
            self.assertEqual(classify_failure(rec), want_class)
            self.assertTrue(rec["cause"])  # named root cause present
        # 3-channel PCM is rejected UNSUPPORTED by the C-mirroring decoder
        rec = decode_row(_FakeArchive(pcm_wav(channels=3)), None,
                         {"n": "t.wav", "bi": 0, "sz": 0, "csize": 0,
                          "flags": "EXISTS"}, full_roundtrip=False)
        self.assertEqual(classify_failure(rec), "decode-reject:UNSUPPORTED")
        # extract errors keep the reader's own message as root cause
        rec = {"verdict": "EXTRACT_ERR", "cause": "extract: boom",
               "rt_verdict": None, "rt_cause": None}
        self.assertEqual(classify_failure(rec), "extract-error")

    def test_attrs_status_rules(self):
        self.assertEqual(classify_attrs(False, 0, 0, 0), "na-absent")
        self.assertEqual(classify_attrs(True, 0, 0, 0), "na-zero")
        self.assertEqual(classify_attrs(True, 476, 476, 0), "fresh")
        self.assertEqual(classify_attrs(True, 476, 0, 476), "stale")
        self.assertEqual(classify_attrs(True, 10, 7, 3), "stale")

    def test_stride_and_spot_picks_deterministic(self):
        items = [f"n{i:03d}.wav" for i in range(100)]
        a = stride(items, 20)
        b = stride(items, 20)
        self.assertEqual(a, b)
        self.assertEqual(len(a), 20)
        self.assertEqual(stride(items[:10], 20), items[:10])
        listings = {k: [{"n": f"{k}{i}.wav"} for i in range(33)]
                    for k in MISSION_ARCHIVES}
        picks = spot_picks(listings, 20)
        self.assertEqual(len(picks), 80)
        self.assertEqual(picks, spot_picks(listings, 20))
        for key in MISSION_ARCHIVES:
            self.assertEqual(sum(1 for k, _ in picks if k == key), 20)

    def test_identity_digest_stable_and_sensitive(self):
        rows = [{"n": "a.wav", "sz": 2, "fnv": "AB", "sha256": "x",
                 "verdict": "DECODE_OK"},
                {"n": "b.wav", "sz": 3, "fnv": "CD", "sha256": "y",
                 "verdict": "DECODE_OK"}]
        self.assertEqual(identity_digest(rows), identity_digest(list(rows)))
        other = [dict(rows[0], fnv="FF"), rows[1]]
        self.assertNotEqual(identity_digest(rows), identity_digest(other))


class _FakeArchive:
    """Minimal stand-in letting decode_row run against authored bytes."""

    def __init__(self, data: bytes):
        self.data = data
        self.blocks = [mpq.Block(0, 0, len(data), len(data),
                                 mpq.FLAG_EXISTS)]

    def read_block(self, block, name=None):
        return self.data


# ---------------------------------------------------------------------------
# Tier B: landed census evidence (SKIP when absent)
# ---------------------------------------------------------------------------

def _latest_census() -> dict | None:
    path = os.path.join(BUILD, "runs.jsonl")
    if not os.path.isfile(path):
        return None
    tags = []
    with open(path) as fh:
        for line in fh:
            try:
                tags.append(json.loads(line))
            except ValueError:
                pass
    return tags[-1] if tags else None


class _TierBBase(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.census_path = os.path.join(BUILD, "census-%s.json"
                                       % (cls._tag(),))
        if not os.path.isfile(cls.census_path):
            raise unittest.SkipTest(
                f"census evidence absent: {cls.census_path} (run: "
                f"python3 {os.path.basename(__file__)} census)")
        with open(cls.census_path) as fh:
            cls.census = json.load(fh)
        cls.state_path = os.environ.get("WAV_RESWEEP_STATE",
                                        os.path.join(BUILD, "state.json"))
        if not os.path.isfile(cls.state_path):
            raise unittest.SkipTest(f"state absent: {cls.state_path}")
        with open(cls.state_path) as fh:
            cls.state = json.load(fh)

    @classmethod
    def _tag(cls):
        latest = _latest_census()
        if latest is None:
            raise unittest.SkipTest("no runs.jsonl (census never run)")
        return latest["tag"]


class TierBCensus(_TierBBase):
    """Validate the landed census against the live sandbox archives."""

    def test_all_mission_archives_present(self):
        for key in MISSION_ARCHIVES:
            self.assertIn(key, self.census["archives"])

    def test_counts_match_live_listing(self):
        live = {}
        for key in MISSION_ARCHIVES:
            a, fh = open_sandbox(key)
            live[key] = len(list_wavs(a))
            fh.close()
            del a
        for key, n in live.items():
            self.assertEqual(self.census["archives"][key]["wavs"], n,
                             f"{key}: census count != live listing")
        self.assertGreaterEqual(sum(live.values()), 4000)

    def test_every_row_has_verdict_and_identity(self):
        for key in MISSION_ARCHIVES:
            rows = self.state["archives"][key]["rows"]
            self.assertEqual(len(rows), self.census["archives"][key]["wavs"])
            for r in rows:
                self.assertIn(r["verdict"],
                              ("DECODE_OK", "DECODE_REJECT", "EXTRACT_ERR"))
                if r["verdict"] == "DECODE_OK":
                    self.assertTrue(r["sha256"] and r["fnv"]
                                    and r["crc32"] is not None)

    def test_failures_all_classified_with_named_cause(self):
        failures = self.census["failures"]
        for f in failures:
            self.assertTrue(f["cause"], f"{f}: no named root cause")
            self.assertTrue(f["class"].startswith(
                ("extract-error", "decode-reject:", "roundtrip-")),
                f"{f}: unclassified failure")
        counted = sum(
            a["decode_reject"] + a["extract_err"]
            for a in self.census["archives"].values())
        for key in MISSION_ARCHIVES:
            rows = self.state["archives"][key]["rows"]
            counted += sum(1 for r in rows
                           if r.get("rt_verdict") == "BYTE_DIFF")
        self.assertEqual(len(failures), counted)

    def test_spot_tier_meets_bar_with_full_parity(self):
        spot = self.census["spot"]
        self.assertGreaterEqual(spot["n"], SPOT_BAR)
        self.assertEqual(spot["byte_diff"], 0, "roundtrip BYTE_DIFF")
        self.assertEqual(spot["reject"], 0, "roundtrip REJECT")
        # byte-parity 100%: every PCM spot file EXACT (IMA files, if any,
        # are decode-truth tier by the landed lane's R6 rule, not failures)
        pcm = spot["n"] - spot["ima"]
        self.assertEqual(spot["exact"], pcm)

    def test_attrs_classified_per_archive(self):
        for key in MISSION_ARCHIVES:
            agg = self.census["archives"][key]
            self.assertIn(agg["attrs_status"],
                          ("fresh", "stale", "na-zero", "na-absent"))
            if agg["attrs_status"] == "fresh":
                self.assertGreater(agg["attrs_ok"], 0)
                self.assertEqual(agg["attrs_mismatch"], 0)
            if agg["attrs_status"] == "stale":
                self.assertGreater(agg["attrs_mismatch"], 0)
            if agg["attrs_status"].startswith("na"):
                self.assertEqual(agg["attrs_ok"] + agg["attrs_mismatch"], 0)

    def test_live_spot_recheck(self):
        """Independent re-decode of recorded spot rows: identity must hold."""
        checked = 0
        for key in MISSION_ARCHIVES:
            rows = [r for r in self.state["archives"][key]["rows"]
                    if r.get("spot")]
            if not rows:
                continue
            a, fh = open_sandbox(key)
            attrs = a.attributes()
            for r in stride(rows, 2):
                if r["sz"] > MAX_SPOT_RECHECK_BYTES:
                    continue
                live = decode_row(a, attrs, r, full_roundtrip=False)
                self.assertEqual(live["verdict"], "DECODE_OK")
                self.assertEqual(live["sha256"], r["sha256"],
                                 f"{key}:{r['n']} sha256 drift")
                self.assertEqual(live["fnv"], r["fnv"],
                                 f"{key}:{r['n']} fnv drift")
                checked += 1
            fh.close()
            del a
        self.assertGreaterEqual(checked, 4)

    def test_two_run_stability(self):
        """Rerun stability x2: the two latest full passes must agree on the
        per-file identity digest AND the aggregate tables."""
        runs = []
        with open(os.path.join(BUILD, "runs.jsonl")) as fh:
            for line in fh:
                try:
                    runs.append(json.loads(line))
                except ValueError:
                    pass
        full = [r for r in runs
                if r["totals"]["wavs"] == sum(
                    a["wavs"] for a in r["archives"].values())]
        if len(full) < 2:
            self.skipTest(f"only {len(full)} complete run(s) recorded; "
                          f"rerun the census driver for the x2 bar")
        last, prev = full[-1], full[-2]
        self.assertEqual(last["digest"], prev["digest"],
                         "per-file identity digest differs between runs")
        self.assertEqual(last["totals"], prev["totals"])
        self.assertEqual(last["spot"], prev["spot"])


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "census":
        sys.exit(census_main(sys.argv[2:]))
    unittest.main(verbosity=2)
