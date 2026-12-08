#!/usr/bin/env python3
"""run_postmortem.py — the automated fleet run postmortem verifier.

Replaces the ad-hoc per-run verification (tools/recomp/difftest/
run_postmortem.py, the walkfix-era report script) with a machine-readable
verdict over ONE completed run directory. Given a run dir it reports:

  1. guest outcome   — manifest returncode/elapsed vs guest_timeout_s,
                       whether the guest pid is still alive;
  2. save state      — the .d2s waypoint section through
                       tools/recomp/difftest/wp_check.py's parsing
                       (imported, the same layout constants and bitfield
                       decoder): act-I bits of all three difficulties
                       reported by name, CHANGED/IDENTICAL vs the seed.
                       ACT-I BIT0 (Rogue Encampment) is pre-set in the
                       fleet seed AND rewritten by any in-world act-1
                       save (the run55 control) — it is never an
                       activation witness. BIT1 = Cold Plains is THE
                       target metric (0 in both seeds; no control can
                       reproduce a 0x00 -> 0x01 flip). All bits are
                       reported; claims are judged on bits 1+;
  3. hero progress   — name/class/level, the died flag, the
                       per-difficulty act+active bytes, and the "gf"
                       stat list (experience/gold/life/mana/stamina)
                       read straight from the .d2s. Position is NOT
                       stored in a v96 .d2s (docs/reversing/D2S.md) —
                       reported as null; live position goes through
                       the gamectl unit accessors (GAME_CONTROL_API.md);
  4. FIFO traffic    — replies counted out of gamectl.log's SENT lines
                       and stdout.txt's guest-side lines (WALKTO /
                       MEM / MEMW / CALLGUEST(F) / INPUT* / errors),
                       plus the walker's `[tag] ARRIVED` tags, the
                       attach / REFUSE / GUEST-DIED lines and the
                       gamectl.sent.jsonl write-failure audit;
  5. shot census     — shot count, last-shot mtime vs the manifest's
                       ended_utc. Archived runs keep only shots.list
                       (frames deleted at archive time) — the census
                       then reports the index count and no mtimes.

Save discovery covers both layouts: a live run dir's
`sandbox/Diablo II/Save/*.d2s` and the lane archive's `save/*.d2s`
(lane_run.sh keeps the save next to the records). When the manifest
records `save_after` hashes they are verified against the save bytes.

Verdict and exit codes (the classification is a pure function —
classify(); tests/glm_wave2/run_postmortem_test.py pins it):

    0  clean finish      rc 0 self-exit recorded AND a save is present
    2  guest died early  rc nonzero (incl. the rc-4 watchdog kill), or
                         the runner never recorded an exit (no
                         returncode/ended_utc), or the guest pid is
                         STILL ALIVE (the run10 wedge class — kill it,
                         then re-run)
    3  no save found     clean rc-0 exit but no .d2s in either layout
    1  operational error no/unreadable manifest.json (not a verdict)

Usage:
  python3 tools/fleet/run_postmortem.py <run-dir> [--seed SEED.d2s]
                                        [--json-only]

JSON goes to stdout (the machine verdict), the human summary below it.
Stdlib only; exit codes as above.
"""
from __future__ import annotations

import argparse
import calendar
import hashlib
import importlib.util
import json
import os
import re
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "recomp" / "difftest"))
import wp_check  # the .d2s waypoint-section parser (read_section et al.)

EXIT_ERROR = 1
EXIT_CLEAN = 0
EXIT_DIED_EARLY = 2
EXIT_NO_SAVE = 3
VERDICT_EXIT = {
    "clean finish": EXIT_CLEAN,
    "guest died early": EXIT_DIED_EARLY,
    "no save found": EXIT_NO_SAVE,
}

ISO_UTC = "%Y-%m-%dT%H:%M:%SZ"

# docs/reversing/D2S.md fixed-header offsets (v96, verified against the
# oracle runtime/src/d2s.c and the real fleet saves).
OFF_NAME = 0x014        # 16 bytes, NUL-padded
OFF_STATUS = 0x024      # bit2 hardcore, bit3 died, bit5 expansion
OFF_CLASS = 0x028
OFF_LEVEL = 0x02B
OFF_CREATED = 0x030     # u32 time() at first creation
OFF_SAVED = 0x034       # u32 time() at last save
OFF_DIFFICULTY = 0x0A8  # 3 bytes: bits0-2 act, bit7 active
OFF_GF = 0x2FD          # "gf" stat section (body start)

CLASSES = ("Amazon", "Sorceress", "Necromancer", "Paladin", "Barbarian",
           "Druid", "Assassin")

# The "gf" list is a bit stream: 9-bit stat id, then the value in the
# stat's CSvBits width, until id 0x1FF (zero-valued stats are omitted).
# Widths are the 1.10 ItemStatCost CSvBits column. The in-tree tree
# carries no ItemStatCost.txt (priv/-gated), so the widths the fleet
# saves actually use are PINNED here, derived by solving seed11's stream
# end-to-end (every value matched the known fresh-Barbarian baselines:
# str 30/ene 10/dex 20/vit 25, life/mana/stamina <<8, level 1; the
# stream consumed to the exact 0x1FF terminator and "if" tag):
#   attributes 0-3 -> 10 bits, derived 6-11 -> 21 bits, level 12 -> 7,
#   experience 13 / gold 14 / gold bank 15 -> 32 (standard).
# An unknown id stops the walk (reported, never guessed).
GF_CSV_BITS = {0: 10, 1: 10, 2: 10, 3: 10,
               6: 21, 7: 21, 8: 21, 9: 21, 10: 21, 11: 21,
               12: 7, 13: 32, 14: 32, 15: 32}
GF_VALSHIFT = {6: 8, 7: 8, 8: 8, 9: 8, 10: 8, 11: 8}
GF_NAMES = {0: "strength", 1: "energy", 2: "dexterity", 3: "vitality",
            4: "statpts", 5: "skillpts", 6: "life", 7: "maxlife",
            8: "mana", 9: "maxmana", 10: "stamina", 11: "maxstamina",
            12: "level", 13: "experience", 14: "gold", 15: "goldbank",
            16: "remaining_skills", 17: "commands", 18: "left_skill",
            19: "right_skill", 20: "left_swap_skill",
            21: "right_swap_skill", 22: "current_displayed_skill"}
GF_DISPLAY = {"experience", "gold", "goldbank", "level",
              "strength", "energy", "dexterity", "vitality",
              "life", "maxlife", "mana", "maxmana",
              "stamina", "maxstamina"}

# FIFO reply classes (docs/fleet/GAME_CONTROL_API.md "Surface";
# CALLGUESTF must be tested before CALLGUEST — it is a prefix).
REPLY_CLASSES = (
    ("WALKTO-ERR", "walkto_err"),
    ("WALKTO", "walkto"),
    ("MEM-ERR", "mem_err"),
    ("MEMW", "memw"),
    ("MEM", "mem"),
    ("CALLGUESTF", "callguestf"),
    ("CALLGUEST", "callguest"),
    ("INPUT-SHOT", "shot"),
    ("INPUT-STREAM", "input_stream"),
    ("INPUT", "input"),
    ("FAIL", "fail"),
    ("BLOCKER", "blocker"),
)

LOG_LINE = re.compile(r"^(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ) (.*)$")


# --------------------------------------------------------------------- #
# the verdict — a pure function (unit-tested fixture-free)
# --------------------------------------------------------------------- #
def classify(returncode, ended_utc, pid_alive, save_found,
             elapsed_s=None, timeout_s=None):
    """One run's outcome -> (verdict, reason). Verdict in VERDICT_EXIT."""
    if pid_alive:
        return ("guest died early",
                f"guest pid is STILL ALIVE — the run has no outcome yet "
                f"(the run10 wedge class); kill it, then re-run")
    if returncode is None or ended_utc is None:
        return ("guest died early",
                "the runner never recorded the guest's exit "
                "(no returncode/ended_utc in manifest.json) — the run "
                "ended without collecting the guest")
    if returncode != 0:
        at_timeout = (timeout_s is not None and elapsed_s is not None
                      and elapsed_s >= timeout_s - 1.0)
        why = ("watchdog kill at the configured timeout "
               f"({elapsed_s:.1f}s >= {timeout_s}s)"
               if at_timeout else
               (f"guest killed by signal {-returncode}"
                if returncode < 0 else f"guest exit code {returncode}")
               + (f" after {elapsed_s:.1f}s (the probe's watchdog/kill "
                  f"code, before any recorded timeout)"
                  if returncode == 4 else ""))
        return ("guest died early", why)
    if not save_found:
        return ("no save found",
                "clean rc-0 exit but no .d2s in sandbox/Diablo II/Save/ "
                "or archive save/ — the run's save product is missing "
                "(completed runs' sandboxes are deleted at archive time; "
                "lane_run.sh keeps save/ for runs it archives)")
    return ("clean finish",
            f"rc 0 self-exit after {elapsed_s:.1f}s with a save present")


# --------------------------------------------------------------------- #
# FIFO grammar
# --------------------------------------------------------------------- #
def reply_class(line):
    """A guest reply line -> its class, or None for non-reply lines."""
    for prefix, cls in REPLY_CLASSES:
        if line.startswith(prefix):
            return cls
    return None


def parse_gamectl_log(text):
    """gamectl.log: the driver's audited view (SENT '...' -> 'reply')."""
    out = {"lines": 0, "attached": False, "refuse": 0, "guest_died": 0,
           "commands": 0, "walkto_commands": 0, "sent_replies": {},
           "unanswered_sends": 0, "arrivals": [], "arrival_tags": [],
           "tail_save": None, "esc_retry": 0, "last_utc": None}
    for ln in text.splitlines():
        m = LOG_LINE.match(ln)
        if not m:
            continue
        out["lines"] += 1
        out["last_utc"] = m.group(1)
        msg = m.group(2)
        if msg.startswith("attached: run="):
            out["attached"] = True
        elif msg.startswith("REFUSE"):
            out["refuse"] += 1
        elif "GUEST-DIED" in msg:
            out["guest_died"] += 1
        elif msg.startswith("SENT "):
            out["commands"] += 1
            if "'walkto " in msg or msg.startswith("SENT 'walkto"):
                out["walkto_commands"] += 1
            rep = msg.split("-> ", 1)
            if len(rep) < 2 or rep[1] == "None":
                out["unanswered_sends"] += 1
                continue
            cls = reply_class(rep[1].strip().strip("'"))
            key = cls or "other"
            out["sent_replies"][key] = out["sent_replies"].get(key, 0) + 1
        else:
            a = msg.find("] ARRIVED")
            if msg.startswith("[") and a > 0:
                tag = msg[1:a]
                out["arrivals"].append(tag)
                if tag not in out["arrival_tags"]:
                    out["arrival_tags"].append(tag)
            elif msg.startswith("tail done; save "):
                out["tail_save"] = msg.rsplit("save ", 1)[1]
            elif msg.startswith("save unchanged;"):
                out["esc_retry"] += 1
    return out


def parse_stdout_replies(text):
    """stdout.txt: the guest's own reply lines, counted independently."""
    counts = {}
    for ln in text.splitlines():
        cls = reply_class(ln)
        if cls:
            counts[cls] = counts.get(cls, 0) + 1
    return counts


def parse_sent_jsonl(text):
    """gamectl.sent.jsonl: the per-write audit (gamectl.py Driver)."""
    records = 0
    failures = 0
    for ln in text.splitlines():
        ln = ln.strip()
        if not ln:
            continue
        try:
            rec = json.loads(ln)
        except ValueError:
            continue
        records += 1
        if "error" in rec:
            failures += 1
    return {"records": records, "write_failures": failures}


# --------------------------------------------------------------------- #
# the .d2s reads
# --------------------------------------------------------------------- #
def find_save(run_dir):
    """The run's .d2s: live sandbox layout first, then the lane archive's
    save/ copy. Returns (path, layout) or (None, None)."""
    for sub, layout in ((Path("sandbox") / "Diablo II" / "Save", "sandbox"),
                        (Path("save"), "archive")):
        d = run_dir / sub
        if d.is_dir():
            saves = sorted(d.glob("*.d2s"))
            if saves:
                return saves[0], layout
    return None, None


def _bit(data, pos, n):
    """LSB-first bit read (runtime/src/d2s.c br_take semantics)."""
    v = 0
    for i in range(n):
        v |= ((data[(pos + i) // 8] >> ((pos + i) % 8)) & 1) << i
    return v


def read_gf_stats(data):
    """The "gf" list after the header: tag through the bit stream (16
    bits), then (9-bit id, CSvBits value) pairs to 0x1FF. Returns
    (stats, stop_reason); unknown ids stop the walk rather than guess."""
    data = data[OFF_GF:]  # the bit stream starts at the 765-byte header end
    stats = []
    pos = 0
    tag = _bit(data, pos, 16)
    if bytes((tag & 0xFF, tag >> 8)) != b"gf":
        return stats, f"no \"gf\" tag at the body start (got {tag:#x})"
    pos += 16
    for _ in range(512):  # d2r_d2s_max_stats cap
        sid = _bit(data, pos, 9)
        pos += 9
        if sid == 0x1FF:
            return stats, "ok"
        width = GF_CSV_BITS.get(sid)
        if width is None:
            return stats, f"stat id {sid} is outside the pinned widths"
        raw = _bit(data, pos, width)
        pos += width
        name = GF_NAMES.get(sid, f"stat{sid}")
        entry = {"id": sid, "name": name, "raw": raw}
        if sid in GF_VALSHIFT:
            entry["display"] = raw >> GF_VALSHIFT[sid]
        stats.append(entry)
    return stats, "stat cap exceeded"


def hero_progress(path):
    """Everything the .d2s header + gf list say about the hero."""
    data = path.read_bytes()
    if len(data) < 0x2FD:
        raise ValueError(f"{len(data)} bytes — a v96 header needs 0x2FD")
    name = data[OFF_NAME:OFF_NAME + 16].split(b"\x00")[0].decode(
        "ascii", "replace")
    status = data[OFF_STATUS]
    cls = data[OFF_CLASS]
    level = data[OFF_LEVEL]
    diffs = []
    for i in range(3):
        b = data[OFF_DIFFICULTY + i]
        diffs.append({"difficulty": wp_check.DIFF_NAMES[i],
                      "act": (b & 7) + 1, "active": bool(b & 0x80)})
    active = next((f"{d['difficulty']} act {d['act']}"
                   for d in diffs if d["active"]), None)
    stats, stop = read_gf_stats(data)
    hero = {
        "name": name,
        "class": CLASSES[cls] if cls < len(CLASSES) else f"class{cls}",
        "level": level,
        "died": bool(status & 0x08),
        "expansion": bool(status & 0x20),
        "created_utc": None,
        "last_saved_utc": None,
        "difficulty": diffs,
        "active_difficulty": active,
        "stats": {s["name"]: s.get("display", s["raw"]) for s in stats
                  if s["name"] in GF_DISPLAY},
        "gf_stats": stats,
        "gf_parse": stop,
        "position": None,
        "position_note": "a v96 .d2s stores no hero position; live "
                         "position is read through the gamectl unit "
                         "accessors (GAME_CONTROL_API.md)",
    }
    for key, off in (("created_utc", OFF_CREATED),
                     ("last_saved_utc", OFF_SAVED)):
        ts = int.from_bytes(data[off:off + 4], "little")
        if ts > 0:
            hero[key] = time.strftime(
                ISO_UTC, time.gmtime(ts))
    return hero


def waypoint_state(save, seed_path):
    """The waypoint sections through wp_check's own parsing."""
    section = wp_check.read_section(save, "save")
    seed_section = wp_check.read_section(seed_path, "seed")
    act1 = {}
    for d in range(wp_check.WP_DIFFS):
        block = section[8 + d * wp_check.WP_BLOCK:
                        8 + (d + 1) * wp_check.WP_BLOCK]
        word = int.from_bytes(block[2:6], "little")
        named = [wp_check.ACT1_WAYPOINTS[b] for b in wp_check.set_bits(word)
                 if b < len(wp_check.ACT1_WAYPOINTS)]
        act1[wp_check.DIFF_NAMES[d]] = {
            "bits": wp_check.set_bits(word),
            "named": named,
            "rogue_encampment": bool(word & 1),
            "cold_plains": bool(word & 2),
        }
    seed_word = int.from_bytes(seed_section[10:14], "little")
    acts_higher = {}
    for d in range(wp_check.WP_DIFFS):
        block = section[8 + d * wp_check.WP_BLOCK:
                        8 + (d + 1) * wp_check.WP_BLOCK]
        acts_higher[wp_check.DIFF_NAMES[d]] = [
            f"{wp_check.ACT_NAMES[a]}: "
            f"0x{int.from_bytes(block[2 + a * 4:6 + a * 4], 'little'):08x}"
            for a in range(1, 5)]
    diffs = [i for i in range(len(section))
             if section[i] != seed_section[i]]
    return {
        "parser": f"tools/recomp/difftest/wp_check.py "
                  f"(@0x{wp_check.OFF_WAYPOINTS:x}.."
                  f"0x{wp_check.OFF_WP_TRAILER:x})",
        "seed": str(seed_path),
        "verdict": "CHANGED" if diffs else "IDENTICAL",
        "differing_bytes": len(diffs),
        "act1": act1,
        "acts_2_to_5": acts_higher,
        "cold_plains_set": any(v["cold_plains"] for v in act1.values()),
        "cold_plains_note": "act-I bit1 is THE claim metric — 0 in both "
                            "seeds, so a set bit witnesses an activation "
                            "no control reproduces",
        "seed_act1_bit0_set": bool(seed_word & 1),
        "seed_saturation_note": "act-I bit0 (Rogue Encampment) is "
                                "pre-set in the seed AND rewritten by "
                                "any in-world act-1 save (the run55 "
                                "control) — never an activation "
                                "witness; judge on bits 1+",
    }


# --------------------------------------------------------------------- #
# shots + guest outcome
# --------------------------------------------------------------------- #
def shot_census(run_dir, ended_utc):
    shots_dir = run_dir / "shots"
    entries = []
    source = None
    if shots_dir.is_dir():
        entries = sorted(p for p in shots_dir.iterdir() if p.is_file())
        source = "shots/"
    elif (run_dir / "shots.list").is_file():
        entries = [ln for ln in
                   (run_dir / "shots.list").read_text().splitlines()
                   if ln.strip()]
        source = "shots.list (frames deleted at archive; index only)"
    last_mtime = None
    if source == "shots/" and entries:
        last_mtime = max(p.stat().st_mtime for p in entries)
    ended_s = None
    if ended_utc:
        try:
            ended_s = calendar.timegm(
                time.strptime(ended_utc, ISO_UTC))
        except ValueError:
            pass
    delta = (round(last_mtime - ended_s, 1)
             if last_mtime is not None and ended_s is not None else None)
    return {"count": len(entries), "source": source,
            "last_shot_utc": time.strftime(ISO_UTC, time.gmtime(last_mtime))
            if last_mtime is not None else None,
            "manifest_ended_utc": ended_utc,
            "last_shot_minus_end_s": delta,
            "note": "negative = the last shot predates the recorded end"
            if delta is not None else None}


def pid_alive(pid):
    if pid is None or os.name != "posix":
        return False
    return os.path.isdir(f"/proc/{pid}")


# --------------------------------------------------------------------- #
# the report
# --------------------------------------------------------------------- #
def build_report(run_dir, seed_path):
    run_dir = Path(run_dir)
    man_path = run_dir / "manifest.json"
    try:
        man = json.loads(man_path.read_text())
    except (OSError, ValueError) as exc:
        return {"run": run_dir.name,
                "verdict": None,
                "error": f"manifest.json unreadable: {exc}"}
    rc = man.get("returncode")
    ended = man.get("ended_utc")
    elapsed = man.get("elapsed")
    timeout = man.get("guest_timeout_s")
    guest = {"pid": man.get("pid"), "alive": pid_alive(man.get("pid")),
             "returncode": rc, "elapsed_s": elapsed,
             "timeout_s": timeout,
             "started_utc": man.get("started_utc"), "ended_utc": ended,
             "save_after_recorded": "save_after" in man}

    save, layout = find_save(run_dir)
    save_info = {"found": save is not None, "path": str(save) if save else None,
                 "layout": layout}
    if save:
        save_info["sha256"] = hashlib.sha256(save.read_bytes()).hexdigest()
        recorded = (man.get("save_after") or {}).get(save.name)
        if recorded is not None:
            save_info["sha256_matches_save_after"] = (
                recorded == save_info["sha256"])
    verdict, reason = classify(rc, ended, guest["alive"],
                               save is not None, elapsed, timeout)

    save_state = dict(save_info)
    if save:
        try:
            save_state["waypoints"] = waypoint_state(save, seed_path)
        except wp_check.WpError as exc:
            save_state["waypoints"] = {"error": str(exc)}
        try:
            save_state["hero"] = hero_progress(save)
        except (OSError, ValueError) as exc:
            save_state["hero"] = {"error": str(exc)}

    glog = run_dir / "gamectl.log"
    sout = run_dir / "stdout.txt"
    sjl = run_dir / "gamectl.sent.jsonl"
    fifo = {"gamectl_log": parse_gamectl_log(
                glog.read_text(errors="replace") if glog.exists() else ""),
            "stdout_replies": parse_stdout_replies(
                sout.read_text(errors="replace") if sout.exists() else ""),
            "sent_jsonl": parse_sent_jsonl(
                sjl.read_text(errors="replace") if sjl.exists() else "")}

    return {"run": run_dir.name,
            "dir": str(run_dir),
            "verdict": verdict,
            "reason": reason,
            "guest": guest,
            "save": save_state,
            "fifo": fifo,
            "shots": shot_census(run_dir, ended)}


def human_summary(rep):
    if rep.get("verdict") is None:
        return f"POSTMORTEM {rep['run']}: ERROR — {rep.get('error')}"
    g = rep["guest"]
    lines = [f"POSTMORTEM {rep['run']}: {rep['verdict'].upper()} — "
             f"{rep['reason']}"]
    lines.append(f"  guest    pid {g['pid']} alive={g['alive']} "
                 f"rc={g['returncode']} elapsed={g['elapsed_s']}s "
                 f"(timeout {g['timeout_s']})")
    s = rep["save"]
    if s.get("found"):
        lines.append(f"  save     {s['path']} ({s['layout']} layout)")
        wp = s.get("waypoints") or {}
        if "error" in wp:
            lines.append(f"  waypoints ERROR: {wp['error']}")
        else:
            a1 = wp["act1"]
            named = {d: ", ".join(v["named"]) or "-" for d, v in a1.items()}
            lines.append(f"  waypoints {wp['verdict']} vs seed "
                         f"({wp['differing_bytes']} byte(s) differ)")
            for d in ("Normal", "Nightmare", "Hell"):
                lines.append(f"    {d:9s} act-I bits "
                             f"{a1[d]['bits']}  {named[d]}")
            cold = [d for d, v in a1.items() if v["cold_plains"]]
            lines.append(f"    Cold Plains (bit1, THE metric): "
                         f"{'SET in ' + ', '.join(cold) if cold else 'clear everywhere'}"
                         f"; bit0 pre-seeded: "
                         f"{wp['seed_act1_bit0_set']}")
        h = s.get("hero") or {}
        if "error" in h:
            lines.append(f"  hero     ERROR: {h['error']}")
        else:
            st = h.get("stats") or {}
            extra = (f", exp {st.get('experience', 0)}" if st
                     else ", (no gf stats read)")
            if h.get("gf_parse") != "ok":
                extra += f" [gf parse: {h['gf_parse']}]"
            lines.append(f"  hero     {h['name']} the {h['class']}, "
                         f"level {h['level']}" + extra
                         + (f", {h['active_difficulty']}"
                            if h.get("active_difficulty") else "")
                         + (" (DIED flag set)" if h.get("died") else ""))
    else:
        lines.append("  save     NOT FOUND — no waypoint/hero section")
    f = rep["fifo"]
    gl = f["gamectl_log"]
    rep_counts = gl["sent_replies"]
    lines.append(f"  fifo     attached={gl['attached']} commands="
                 f"{gl['commands']} (walkto {gl['walkto_commands']}) "
                 f"refuse={gl['refuse']} unanswered="
                 f"{gl['unanswered_sends']}")
    lines.append(f"           replies: " + (", ".join(
        f"{k} {v}" for k, v in sorted(rep_counts.items())) or "none")
        + f"; arrivals {len(gl['arrivals'])}"
        + (f" (tags {', '.join(gl['arrival_tags'])})"
           if gl["arrival_tags"] else ""))
    sr = f["stdout_replies"]
    if sr:
        lines.append("           guest stdout: " + ", ".join(
            f"{k} {v}" for k, v in sorted(sr.items())))
    lines.append(f"  shots    {rep['shots']['count']} "
                 f"({rep['shots']['source']}"
                 + (f"; last {rep['shots']['last_shot_utc']}, "
                    f"{rep['shots']['last_shot_minus_end_s']}s vs end"
                    if rep["shots"]["last_shot_minus_end_s"] is not None
                    else "") + ")")
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description=__doc__.splitlines()[0])
    ap.add_argument("run_dir", type=Path)
    ap.add_argument("--seed", type=Path, default=wp_check.DEFAULT_SEED,
                    help="reference .d2s for the waypoint diff "
                         "(default: wp_check's seed11 fleet save; for "
                         "act-1 claims wp_check recommends the "
                         "bit0-clear seed11-nowp baseline)")
    ap.add_argument("--json-only", action="store_true",
                    help="suppress the human summary")
    args = ap.parse_args(argv)

    rep = build_report(args.run_dir, args.seed)
    print(json.dumps(rep, indent=1))
    if not args.json_only:
        print()
        print(human_summary(rep))
    if rep.get("verdict") is None:
        return EXIT_ERROR
    return VERDICT_EXIT[rep["verdict"]]


if __name__ == "__main__":
    raise SystemExit(main())
