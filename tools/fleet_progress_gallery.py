#!/usr/bin/env python3
"""Bounded read-only progress image index/gallery from frozen boot evidence.

Builds a self-contained local HTML gallery (plus a machine-readable
index.json) from real captured screenshots recorded by frozen runs,
under this task's own ignored build directory.

Three kinds of evidence are accepted, and `--stage LABEL=PATH`
(repeatable) combines several into one labelled gallery:

  * artifacts evidence (w17-world style): a JSON object whose
    `artifacts` map records PNG paths and their sha256.
  * screenshots manifest (w22-world-unit gfx style): a JSON array of
    `{source, source_sha256, png, png_sha256, pixel_exact}` records. A
    sibling `evidence.json` in the same run directory, when present, is
    read read-only to restate run facts (status, blocker, stats, world
    frame). The PNG is only shown when BOTH its own recorded hash and
    the hash of its frozen source PPM match the live tree.
  * run record (w24-world-play style): a JSON array of per-attempt
    objects, each naming its attempt in a string `run` key. This stage
    embeds no images: it restates every attempt record verbatim (rc,
    blocker, stats, input, state rows, saves) plus -- hash-verified --
    each attempt's sealed runner report (`frozen/build/<run>/report.json`
    status/scope) and the owning run's own LIMIT lines from a sibling
    `verify-final.log`, so failed replays and runner limitations stay
    visible next to the picture stages.

Three read-only format adapters keep manifest stages evidence-bound:

  * attempt-facts adapter: a screenshots manifest living in a
    `<attempt>-png/` subdirectory with no sibling `evidence.json` picks
    its facts from the parent run record (the record whose `run` key
    matches the directory name without the trailing `-png`).
  * run-log facts adapter (w26-registry-reload / w29-world-gameplay
    layout): a manifest whose parent run directory publishes no
    `evidence.json` at all picks its facts from that run's own
    published files, restated verbatim and hash-verified -- the run's
    `verify-final.log` (PASS and LIMIT lines), its own string-observation
    `visual-review.json` (`reviewed` file names, `observations`,
    `observed`, `acceptance`, `not_claimed`) and its own sealed artifact
    `manifest.json` (path->sha256 entries, including the canonical
    library). Nothing is invented for a file that does not exist. The
    older recorded full-state-replay failure stays verbatim in its own
    stage: a later run's own PASS lines are distinct-run evidence
    annotating, never upgrading or erasing, that failure.
  * visual-review adapter: a `visual-review.json` next to the manifest
    (or one level up) contributes per-image observations, attached only
    when the observation's recorded sha256 equals the current PNG's
    verified hash, and matching world-record state rows are attached by
    exact file-stem/label equality. Stage-specific facts are restated,
    never inferred: visual differences between captures (for example
    rain) are never read as movement proof.

The run-log facts adapter also covers a run whose own directory
publishes only a sealed artifact manifest (w32-bridge-exit layout): when
the run directory has no `verify-final.log` of its own, the lines of the
parent task's shared verification log that name THIS RUN exactly (known
marker + the run directory name as second token) are restated verbatim
and hash-verified -- sibling-route lines and lines naming no run are
never attached to this stage -- and STATE lines of the exact recorded
shape additionally bind their level/tile fact to the capture whose file
stem ends with the row's label. A shared plain-text parent
`visual-review.txt` is restated verbatim at stage level only (it pairs
no per-image hashes, so nothing in it is attached to individual
images). Nothing is invented for a line or file that does not exist.

The run-log facts adapter also covers a run that publishes its own
validated combat record and plain-text review (w33-combat-observation
layout): the run's `combat-result.json` (owner record of one bounded
deliberate attack: classification, target identity, per-label target
observations with raw client health, `normalized_health_percent`,
persisted experience and save sizes, and the record's own limitation
strings) is restated verbatim and hash-verified, and validated against
the run's own immutable artifact seal when the run publishes one that
covers the record's exact path and sha256. A per-label observation
binds to the capture whose file stem ends with the label -- verified
matches only. The run's own plain-text `visual-review.txt` (it pairs
no per-image hashes) is restated verbatim at stage level only. Combat
facts come only from these owner records: this gallery derives nothing
from pixels, claims no general combat-system acceptance, and makes no
second-session combat-save reload claim (a reload, if verified, is its
own boot owner's distinct evidence).

Guarantees:

  * READ-ONLY inputs: evidence files, manifests and every image are only
    opened for reading; a before/after tree hash proves the tool changed
    nothing outside its own output directory.
  * REAL captured images only: each embedded image is checked against
    the sha256 recorded in the evidence/manifest (and, for manifests,
    against its frozen source PPM) and must carry a PNG signature. No
    placeholder, no generated mockup, no re-rendered frame; screenshots
    are embedded byte-for-byte and never altered.
  * Honest labels: every image is labelled twice -- "captured" (what the
    frozen run's evidence records) and "current" (what the live tree
    contains right now: match / drifted / missing / not-png / too-large
    / missing-source / stale-source). Stages are labelled too, so older
    captures stay visible as historical stages.
  * No status upgrades: each stage's status/blocker is restated verbatim
    (e.g. "blocked", "kind=timeout seconds=65") and no newer boot status
    is claimed. A recorded world frame proves world entry only: it is
    never worded as gameplay-complete, and visual differences between
    captures (for example rain) are explicitly not movement proof.

Usage:

  python3 tools/fleet_progress_gallery.py \
      --stage "historical: w17-world"=build/w17-world/evidence.json \
      --stage "first world capture: w22 gfx run-8y84fweh"=build/w22-world-unit/gfx/run-8y84fweh/screenshots.json \
      --stage "w24 attempt2 movement/dialogue"=build/w24-world-play/run-3fneosm3/attempt2-png/manifest.json \
      --stage "w24 run record (per-attempt facts, no images)"=build/w24-world-play/run-3fneosm3/evidence.json \
      --out build/w28-gallery-reload

Without --stage, the tool behaves as before: a single-evidence gallery
(default --evidence build/w17-world/evidence.json).

Exit codes: 0 = gallery written, every entry matches its evidence;
1 = gallery written but at least one entry is missing/drifted/not-png/
too-large/missing-source/stale-source or a whole stage is missing;
2 = every requested stage's evidence is missing/unreadable/has no PNG
artifacts (a run-record stage with no readable attempt records also
counts as unusable), or the output path was refused -- nothing is
written.
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import html
import json
import struct
import sys
import time
from pathlib import Path

DEFAULT_EVIDENCE = "build/w17-world/evidence.json"
DEFAULT_OUT = "build/w20-progress-images"

# Bounds: the gallery stays small and the tool stays fast even if a peer
# ever records many or huge images.
MAX_IMAGES = 32                    # entries shown per stage (CLI: --max-images)
MAX_EMBED_BYTES = 8 << 20          # per-image embed cap (CLI: --max-embed-mib)
MAX_HASH_BYTES = 64 << 20          # per-image hashing cap (refuses above)

PNG_MAGIC = b"\x89PNG\r\n\x1a\n"

# Captions for the known captures, worded from the owning runs' own
# published statuses (w17-world: "exact conversions of menu present300 /
# named Barbarian form present622"; w22-world-unit gfx: pixel-exact
# conversions recorded in screenshots.json, visual review "player in
# camp, NPCs including Warriv, rain and the game HUD"). Any other
# artifact gets a generic caption rather than an invented one.
KNOWN_CAPTIONS = {
    "build/w17-world/menu.png":
        "Captured main-menu frame (input presents=300) before the frozen "
        "run's first blocker; converted from entry.shots/00-menu.ppm.",
    "build/w17-world/creation-form.png":
        "Captured hero-creation form with the named Barbarian 'FleetHero' "
        "(input presents=622) before the frozen run's first blocker; "
        "converted from entry.shots/03-named-form.ppm.",
    "build/w22-world-unit/gfx/run-8y84fweh/final-frame.png":
        "Final captured frame of the frozen w22 gfx run, converted "
        "pixel-exact from entry.frame.ppm: player character in camp, NPCs "
        "including Warriv, rain and the game HUD. First actual world-entry "
        "capture -- evidence of world entry only, not movement, combat or "
        "gameplay completion; the rain is weather, not movement proof.",
    "build/w22-world-unit/gfx/run-8y84fweh/after-create.png":
        "Captured frame immediately after hero creation in the same frozen "
        "w22 gfx run; converted pixel-exact from "
        "entry.shots/04-after-create.ppm.",
    "build/w22-world-unit/gfx/run-8y84fweh/last-scripted-shot.png":
        "Last scripted capture of the frozen w22 gfx run; converted "
        "pixel-exact from entry.shots/05-world-or-blocker.ppm.",
}


def sha256_file(path: Path, cap: int = MAX_HASH_BYTES):
    """sha256 hex of a file read in bounded chunks, or (None, reason)."""
    h = hashlib.sha256()
    total = 0
    try:
        with path.open("rb") as f:
            for chunk in iter(lambda: f.read(1 << 20), b""):
                total += len(chunk)
                if total > cap:
                    return None, f"over hash cap ({cap} bytes)"
                h.update(chunk)
    except OSError as e:
        return None, f"unreadable ({e})"
    return h.hexdigest(), None


def png_dimensions(path: Path):
    """(width, height) from the IHDR, or None if not a well-formed PNG
    header. Reads only the 33-byte signature+IHDR prefix."""
    try:
        with path.open("rb") as f:
            head = f.read(33)
    except OSError:
        return None
    if len(head) < 33 or not head.startswith(PNG_MAGIC):
        return None
    if head[12:16] != b"IHDR":
        return None
    width, height = struct.unpack(">II", head[16:24])
    if width == 0 or height == 0 or width > 1 << 20 or height > 1 << 20:
        return None
    return width, height


def fmt_utc(ts: float) -> str:
    return time.strftime("%Y-%m-%d %H:%M:%S UTC", time.gmtime(ts))


def resolve_under(root: Path, raw: str) -> Path:
    """Resolve a recorded path: relative paths against the root, absolute
    paths as recorded (the frozen manifests record absolute paths into
    this same worktree)."""
    p = Path(raw)
    return p if p.is_absolute() else root / p


def display_path(root: Path, p: Path) -> str:
    """Path as shown in labels: relative to root when it lives there."""
    try:
        return str(p.resolve().relative_to(root.resolve()))
    except (ValueError, OSError):
        return str(p)


def caption_for(display: str) -> str:
    return KNOWN_CAPTIONS.get(
        display,
        KNOWN_CAPTIONS.get(Path(display).name,
                           "Captured PNG artifact recorded in the frozen "
                           "run's evidence."))


# ------------------------------------------------------------- evidence ----

def read_json(path: Path):
    """Parse a JSON file, returning (data, error). Read-only."""
    try:
        return json.loads(path.read_text(encoding="utf-8")), None
    except (OSError, ValueError) as e:
        return None, f"cannot read evidence: {e}"


def is_manifest(data) -> bool:
    """True for a w22-style screenshots manifest: a JSON array whose
    items are objects naming a png and its recorded sha256."""
    return (isinstance(data, list) and bool(data)
            and all(isinstance(i, dict) and i.get("png") and i.get("png_sha256")
                    for i in data))


def is_run_record(data) -> bool:
    """True for a w24-style run-record evidence: a JSON array of
    per-attempt objects, each naming its attempt in a string `run` key
    and recording no images itself."""
    return (isinstance(data, list) and bool(data)
            and all(isinstance(i, dict) and isinstance(i.get("run"), str)
                    for i in data))


def attempt_summary(rec: dict) -> dict:
    """Facts of one attempt record, restated verbatim. Nothing inferred;
    in particular a failed or no-input attempt is kept as recorded."""
    blocker = rec.get("blocker") or {}
    return {
        "run": rec.get("run"),
        "rc": rec.get("rc"),
        "blocker_line": blocker.get("line"),
        "blocker_kind": blocker.get("kind"),
        "stats": rec.get("stats") or {},
        "input": rec.get("input"),
        "world": [{"label": w.get("label"), "x_tile": w.get("x_tile"),
                   "y_tile": w.get("y_tile"), "mode": w.get("mode"),
                   "presents": w.get("presents")}
                  for w in (rec.get("world") or []) if isinstance(w, dict)],
        "saves": [{"path": s.get("path"), "size": s.get("size"),
                   "checksum": s.get("checksum"), "name": s.get("name"),
                   "class": s.get("class"), "level": s.get("level")}
                  for s in (rec.get("saves") or []) if isinstance(s, dict)],
    }


def load_visual_review(run_dir: Path):
    """A visual-review.json next to the evidence file (or one level up,
    the w24 run-record layout), read-only. Returns {path, sha256, method,
    observations} or None. Observations are attached to entries only
    when their recorded sha256 equals the entry's verified current hash."""
    for cand in (run_dir / "visual-review.json",
                 run_dir.parent / "visual-review.json"):
        if cand.is_file():
            data, err = read_json(cand)
            if (err is None and isinstance(data, dict)
                    and isinstance(data.get("observations"), list)):
                sha, _ = sha256_file(cand)
                return {"path": str(cand), "sha256": sha,
                        "method": data.get("method"),
                        "observations": [o for o in data["observations"]
                                         if isinstance(o, dict)
                                         and o.get("path") and o.get("sha256")]}
    return None


def attempt_report_facts(run_root: Path, attempt: str):
    """The attempt's sealed runner report, read-only: path, sha256 and
    the status/scope lines restated verbatim (e.g. status guest-exit,
    scope 'native startup probe; not gameplay, not a menu claim')."""
    rp = run_root / "frozen" / "build" / attempt / "report.json"
    if not rp.is_file():
        return {"path": None, "sha256": None, "status": None,
                "scope": None}
    sha, _ = sha256_file(rp)
    rep, err = read_json(rp)
    if err is not None or not isinstance(rep, dict):
        return {"path": str(rp), "sha256": sha, "status": None,
                "scope": None, "note": "report present but unreadable"}
    return {"path": str(rp), "sha256": sha, "status": rep.get("status"),
            "scope": rep.get("scope")}


def run_record_limits(run_root: Path) -> dict:
    """The owning run's own LIMIT lines from a sibling verification log,
    restated verbatim (failed full-state replay, runner strict=false,
    ...). Hashed; missing/unreadable is labelled, never improvised."""
    out = {"limits": None, "sha256": None, "note": None}
    vp = run_root / "verify-final.log"
    if not vp.is_file():
        out["note"] = ("no verify-final.log next to this run record; its "
                       "LIMIT lines are not available to restate")
        return out
    sha, _ = sha256_file(vp)
    out["sha256"] = sha
    try:
        lines = vp.read_text(encoding="utf-8", errors="replace").splitlines()
    except OSError:
        out["note"] = "verification log present but unreadable"
        return out
    lim = [ln.rstrip() for ln in lines if ln.startswith("LIMIT")]
    out["limits"] = lim or None
    if not lim:
        out["note"] = "no LIMIT lines recorded in this verification log"
    return out


def read_log_lines(path: Path):
    """A text log's lines, read-only, or None when unreadable."""
    try:
        return path.read_text(
            encoding="utf-8", errors="replace").splitlines()
    except OSError:
        return None


def parent_verify_log_facts(run_dir: Path):
    """Parent-task verification-log supplement: the run directory
    publishes no verify-final.log of its own, so the lines of the parent
    task directory's shared verification log that name THIS RUN exactly
    (known marker + the run directory name as the second token) are
    restated verbatim, with the log hash-verified. Sibling-route lines
    and lines naming no run are excluded here, once, for every caller.
    STATE lines of the exact recorded shape (`STATE <run> <label> tile
    <x> <y> level <id>`) additionally parse to state rows whose
    label/tile/level facts bind to the capture whose file stem ends with
    the label; a line that does not match that exact shape is still
    restated as a line but never bound to any image."""
    vp = run_dir.parent / "verify-final.log"
    if not vp.is_file():
        return None
    gated = []
    for ln in read_log_lines(vp) or []:
        tok = ln.split()
        if len(tok) > 1 and tok[0] in PARENT_LOG_MARKERS \
                and tok[1] == run_dir.name:
            gated.append(ln.rstrip())
    if not gated:
        return None
    sha, _ = sha256_file(vp)
    name = run_dir.name
    state_rows = []
    for ln in gated:
        tok = ln.split()
        if (len(tok) == 8 and tok[0] == "STATE" and tok[1] == name
                and tok[3] == "tile" and tok[6] == "level"):
            state_rows.append({"label": tok[2], "x_tile": tok[4],
                               "y_tile": tok[5], "level": tok[7],
                               "text": ln})
    return {"path": str(vp), "sha256": sha, "lines": gated,
            "state_rows": state_rows or None}


def parent_visual_review_txt(run_dir: Path):
    """The parent task directory's shared plain-text visual review
    (visual-review.txt), used only when the run directory publishes no
    visual-review.json of its own. It is a shared review that may cover
    several sibling routes and pairs no per-image hashes, so it is
    restated verbatim at stage level and never attached to individual
    images. Hash-verified; absent means absent."""
    vp = run_dir.parent / "visual-review.txt"
    if not vp.is_file():
        return None
    lines = read_log_lines(vp) or []
    sha, _ = sha256_file(vp)
    return {"path": str(vp), "sha256": sha,
            "lines": [ln.rstrip() for ln in lines][:MAX_LOG_LINES]
            or None}


# Bounded restatement: these logs are small; the caps only keep the
# gallery bounded if a peer ever records a huge log.
MAX_LOG_LINES = 64

REVIEW_STRING_KEYS = ("reviewed", "not_claimed")

# Parent-task verification-log supplement (w32-bridge-exit layout): a
# shared log line may contribute to a run's stage only when it starts
# with one of these markers AND names the run exactly (the run
# directory name as its second token). Sibling-route lines and summary
# lines naming no run stay excluded, so a shared log never bleeds
# another run's facts into this stage.
PARENT_LOG_MARKERS = ("PASS", "LIMIT", "STATE", "RESULT")

# Validated combat record (w33-combat-observation layout): the owner
# record's exact file name and the run's own immutable artifact-seal
# file name it is validated against. The record contributes facts only
# when it parses as the recorded shape (string classification plus a
# list of labelled observation objects).
COMBAT_RECORD_NAME = "combat-result.json"
COMBAT_SEAL_NAME = "artifact-seal.json"


def combat_record_facts(run_dir: Path):
    """The run's own validated combat record (`combat-result.json`),
    read-only and hash-verified, restated verbatim: classification,
    target identity, per-label target observations (raw client health,
    mode, presents), the record's own normalized client health
    percentages, persisted experience and save sizes, and its own
    limitation strings. When the run publishes its own immutable
    artifact seal that covers the record's exact path and sha256, that
    coverage is recorded (`seal_covered`) -- the seal entry itself is
    restated, not live-reverified beyond this hash equality. Returns
    None when the run publishes no such record or it does not parse as
    the recorded shape; nothing is improvised for either."""
    cp = run_dir / COMBAT_RECORD_NAME
    if not cp.is_file():
        return None
    data, err = read_json(cp)
    if (err is not None or not isinstance(data, dict)
            or not isinstance(data.get("classification"), str)
            or not isinstance(data.get("observations"), list)):
        return None
    obs = [o for o in data["observations"]
           if isinstance(o, dict) and isinstance(o.get("label"), str)]
    if not obs:
        return None
    sha, _ = sha256_file(cp)
    target = data.get("target")
    target = target if isinstance(target, dict) else None
    # Mechanical identity read from the record's own fields: do all
    # recorded observations resolve to the record's target identity
    # (same unit/path/statlist)? Stated only when they verifiably do.
    same = all(
        str(o.get("unit")) == str((target or {}).get("unit"))
        and str(o.get("path")) == str((target or {}).get("path"))
        and str(o.get("statlist")) == str((target or {}).get("statlist"))
        for o in obs) if target else False
    out: dict = {
        "path": str(cp), "sha256": sha,
        "classification": data["classification"],
        "target": target,
        "observations": obs,
        "all_observations_match_target": same,
        "normalized_health_percent":
            data.get("normalized_health_percent")
            if isinstance(data.get("normalized_health_percent"), list)
            else None,
        "experience_before": data.get("experience_before"),
        "experience_after": data.get("experience_after"),
        "save_bytes_before": data.get("save_bytes_before"),
        "save_bytes_after": data.get("save_bytes_after"),
        "limitations": None,
        "seal_path": None, "seal_sha256": None, "seal_covered": False,
    }
    lims = data.get("limitations")
    if isinstance(lims, list):
        out["limitations"] = [s for s in lims if isinstance(s, str)]
    sp = run_dir / COMBAT_SEAL_NAME
    if sp.is_file():
        sdata, serr = read_json(sp)
        if serr is None and isinstance(sdata, list):
            ssha, _ = sha256_file(sp)
            covered = any(isinstance(i, dict)
                          and str(i.get("path", "")).endswith(
                              COMBAT_RECORD_NAME)
                          and i.get("sha256") == sha
                          for i in sdata)
            out.update({"seal_path": str(sp), "seal_sha256": ssha,
                        "seal_covered": covered})
    return out


def run_log_facts(run_dir: Path):
    """Run-log facts adapter: facts of a run that publishes no
    evidence.json, taken verbatim from that run's own published files
    (all read-only and hashed): `verify-final.log` (PASS and LIMIT
    lines), `visual-review.json` in its string-observation format
    (`reviewed` file names, `observations` strings, `observed`,
    `acceptance`, `not_claimed`) and the run's sealed artifact
    `manifest.json` (path->sha256 entries). Returns None when none of
    these exist, so the older "manifest alone records no run status"
    wording still applies unchanged. Nothing is inferred: unknown keys
    are ignored, and a missing file is simply absent from the facts.

    When the run directory publishes no verification log of its own,
    the parent task's shared verification log contributes the lines
    naming this run exactly (parent-log supplement, `parent_log`), and
    a shared plain-text parent `visual-review.txt` is restated at stage
    level (`parent_review`). The exact-name gate keeps a shared log
    from bleeding sibling-route facts into this stage, whatever
    directory level the supplements are resolved at.

    The run's own validated combat record (`combat-result.json`,
    `combat`) and its own plain-text `visual-review.txt` (`own_review`)
    are restated verbatim when published (w33-combat-observation
    layout); the plain-text review pairs no per-image hashes, so it
    stays at stage level, and the parent-level plain-text review is
    used only when the run publishes neither a `visual-review.json` nor
    its own plain-text one."""
    out: dict = {"run_log": True, "verify_log": None, "pass_lines": None,
                 "limits": None, "review": None, "seal": None,
                 "combat": None, "own_review": None,
                 "parent_log": None, "parent_review": None}
    found = False
    vp = run_dir / "verify-final.log"
    if vp.is_file():
        found = True
        sha, _ = sha256_file(vp)
        lines = read_log_lines(vp) or []
        out["verify_log"] = {"path": str(vp), "sha256": sha}
        passes = [ln.rstrip() for ln in lines if ln.startswith("PASS")]
        limits = [ln.rstrip() for ln in lines if ln.startswith("LIMIT")]
        out["pass_lines"] = passes[:MAX_LOG_LINES] or None
        out["limits"] = limits[:MAX_LOG_LINES] or None
    cr = combat_record_facts(run_dir)
    if cr is not None:
        found = True
        out["combat"] = cr
    rp = run_dir / "visual-review.json"
    if rp.is_file():
        data, err = read_json(rp)
        if err is None and isinstance(data, dict):
            found = True
            sha, _ = sha256_file(rp)
            review: dict = {"path": str(rp), "sha256": sha}
            for key in REVIEW_STRING_KEYS:
                if isinstance(data.get(key), list):
                    strs = [s for s in data[key] if isinstance(s, str)]
                    review[key] = strs[:MAX_LOG_LINES] or None
            obs = data.get("observations")
            if isinstance(obs, list):
                strs = [s for s in obs if isinstance(s, str)]
                review["observations"] = strs[:MAX_LOG_LINES] or None
            for key in ("observed", "acceptance"):
                if isinstance(data.get(key), str):
                    review[key] = data[key]
            out["review"] = review
    mp = run_dir / "manifest.json"
    if mp.is_file():
        data, err = read_json(mp)
        if (err is None and isinstance(data, list) and bool(data)
                and not is_manifest(data) and not is_run_record(data)
                and all(isinstance(i, dict) and i.get("path") and i.get("sha256")
                        for i in data)):
            found = True
            sha, _ = sha256_file(mp)
            seal: dict = {"path": str(mp), "sha256": sha,
                          "entries": len(data)}
            lib = next((i for i in data
                        if str(i.get("path", "")).endswith("libgame114b.a")),
                       None)
            if lib is not None:
                seal["canonical_library_sha256"] = lib.get("sha256")
            out["seal"] = seal
    if out["verify_log"] is None:
        pl = parent_verify_log_facts(run_dir)
        if pl is not None:
            out["parent_log"] = pl
            found = True
    if out["review"] is None:
        # The run's own plain-text visual review (w33 layout: it pairs
        # no per-image hashes), restated verbatim at stage level only.
        op = run_dir / "visual-review.txt"
        if op.is_file():
            lines = read_log_lines(op) or []
            osha, _ = sha256_file(op)
            out["own_review"] = {"path": str(op), "sha256": osha,
                                 "lines": [ln.rstrip() for ln in lines]
                                 [:MAX_LOG_LINES] or None}
            found = True
        else:
            pr = parent_visual_review_txt(run_dir)
            if pr is not None:
                out["parent_review"] = pr
    return out if found else None


def evidence_summary(ev: dict) -> dict:
    """Facts restated from an evidence.json verbatim. Nothing inferred."""
    blocker = ev.get("blocker") or {}
    saves = ev.get("initial_saves") or []
    artifacts = ev.get("artifacts") or {}
    report = next((p for p in artifacts
                   if Path(p).name == "report.json"), None)
    return {
        "status": ev.get("status"),
        "blocker_line": blocker.get("line"),
        "blocker_kind": blocker.get("kind"),
        "loader": ev.get("loader"),
        "stats": ev.get("stats") or {},
        "input": ev.get("input"),
        "initial_saves": [{"path": s.get("path"), "length": s.get("length"),
                           "checksum": s.get("checksum")} for s in saves],
        "canonical_library_sha256":
            ev.get("canonical_library_sha256") or ev.get("library_sha256"),
        "measured_live_drift": ev.get("measured_live_drift") or [],
        "final_frame_bytes": ev.get("final_frame_bytes"),
        "world_frame_observed": ev.get("world_frame_observed"),
        "visual_review": ev.get("visual_review"),
        "screenshots_manifest_sha256": ev.get("screenshots_manifest_sha256"),
        "accepted_report": ({"path": report, "sha256": artifacts[report]}
                            if report else None),
    }


# -------------------------------------------------------------- entries ----

def new_entry(display: str, recorded) -> dict:
    return {
        "path": display,
        "caption": caption_for(display),
        "recorded_sha256": recorded,
        "present": False, "size": None, "mtime_utc": None,
        "current_sha256": None, "hash_note": None,
        "width": None, "height": None,
        "state": "missing", "embedded": False, "data_uri": None,
        "source": None, "pixel_exact": None,
    }


def classify_png(entry: dict, p: Path, max_embed: int) -> None:
    """Fill in current-tree facts for one recorded PNG, in place."""
    if not p.is_file():
        return
    entry["present"] = True
    try:
        st = p.stat()
        entry["size"] = st.st_size
        entry["mtime_utc"] = fmt_utc(st.st_mtime)
    except OSError:
        pass
    if entry["size"] is not None and entry["size"] > max_embed:
        entry["state"] = "too-large"
        return
    digest, note = sha256_file(p)
    entry["current_sha256"], entry["hash_note"] = digest, note
    if digest is None:
        entry["state"] = "missing"  # unreadable counts as not shownable
        return
    if entry["recorded_sha256"] is not None and digest != entry["recorded_sha256"]:
        entry["state"] = "drifted"
        return
    dims = png_dimensions(p)
    if dims is None:
        entry["state"] = "not-png"
        return
    entry["width"], entry["height"] = dims
    entry["state"] = "match"


def embed_png(entry: dict, p: Path) -> None:
    """Embed the captured bytes byte-for-byte as a data URI."""
    try:
        b64 = base64.b64encode(p.read_bytes()).decode("ascii")
        entry["data_uri"] = f"data:image/png;base64,{b64}"
        entry["embedded"] = True
    except OSError:
        entry["state"] = "missing"


def build_artifacts_entries(ev: dict, root: Path, max_images: int,
                            max_embed: int) -> tuple[list[dict], int]:
    """Classify every PNG artifact of an artifacts-style evidence.json.

    Returns (entries capped at max_images, total png artifacts found).
    Read-only: stat/open for read only.
    """
    artifacts = ev["artifacts"]
    png_paths = [p for p, h in artifacts.items() if p.lower().endswith(".png")]
    entries = []
    for rel in png_paths[:max_images]:
        entry = new_entry(rel, artifacts.get(rel))
        p = resolve_under(root, rel)
        classify_png(entry, p, max_embed)
        if entry["state"] == "match" and entry["size"] <= max_embed:
            embed_png(entry, p)
        entries.append(entry)
    return entries, len(png_paths)


def build_manifest_entries(shots: list, root: Path, max_images: int,
                           max_embed: int, facts=None, review=None
                           ) -> tuple[list[dict], int]:
    """Classify a screenshots manifest. A PNG is only shown when its own
    recorded hash matches AND its frozen source PPM still matches the
    manifest's source hash -- otherwise the provenance chain is labelled
    stale/missing instead of the image being shown or replaced.

    `facts` (when it is an attempt record summary from the attempt-facts
    adapter) contributes verbatim state rows to entries whose file stem
    ends with the row's label. `review` (visual-review adapter)
    contributes per-image observations, attached only when the
    observation's recorded sha256 equals the entry's verified current
    hash and it names this exact PNG -- so a stage-specific observation
    is never shown for an image it does not cover.
    """
    world_rows = (facts or {}).get("world") or []
    observations = (review or {}).get("observations") or []
    run_log = (facts or {}) if (facts or {}).get("run_log") else {}
    run_review = run_log.get("review") or {}
    run_review_names = run_review.get("reviewed") or []
    parent_state_rows = (run_log.get("parent_log") or {}).get(
        "state_rows") or []
    combat_obs = (run_log.get("combat") or {}).get("observations") or []
    entries = []
    for item in shots[:max_images]:
        p = resolve_under(root, str(item.get("png")))
        display = display_path(root, p)
        entry = new_entry(display, item.get("png_sha256"))
        entry["pixel_exact"] = bool(item.get("pixel_exact"))
        classify_png(entry, p, max_embed)
        src_raw = item.get("source")
        source = {"path": None, "recorded_sha256": item.get("source_sha256"),
                  "current_sha256": None, "hash_note": None,
                  "state": "missing-source"}
        if src_raw:
            sp = resolve_under(root, str(src_raw))
            source["path"] = display_path(root, sp)
            if sp.is_file():
                if entry["state"] == "match":
                    sdigest, snote = sha256_file(sp)
                    source["current_sha256"], source["hash_note"] = sdigest, snote
                    if sdigest is None:
                        source["state"] = "missing-source"
                    elif (source["recorded_sha256"] is None
                          or sdigest != source["recorded_sha256"]):
                        source["state"] = "stale-source"
                    else:
                        source["state"] = "match"
                else:
                    # the PNG itself already failed; still report the source
                    sdigest, snote = sha256_file(sp)
                    source["current_sha256"], source["hash_note"] = sdigest, snote
                    if sdigest is not None and source["recorded_sha256"] is not None:
                        source["state"] = ("match" if sdigest == source["recorded_sha256"]
                                           else "stale-source")
        entry["source"] = source
        if entry["state"] == "match":
            if source["state"] != "match":
                entry["state"] = source["state"]
            elif entry["size"] <= max_embed:
                embed_png(entry, p)
        # stage-specific facts, strictly hash/equality-gated: the entry
        # must be a verified match before anything stage-specific is
        # attached to it.
        if entry["state"] == "match":
            stem = p.stem
            for w in world_rows:
                lbl = w.get("label")
                if lbl and stem.endswith(lbl):
                    entry["world_row"] = w
                    break
            # parent-log supplement: the owning run's own verified
            # STATE row (exact recorded shape), bound to the capture
            # whose file stem ends with the row's label -- only on a
            # verified match, like every other stage-specific fact.
            for w in parent_state_rows:
                lbl = w.get("label")
                if lbl and stem.endswith(lbl):
                    entry["parent_state_row"] = w
                    break
            # combat-record adapter: the owning run's own validated
            # combat record, its per-label target observation bound to
            # the capture whose file stem ends with the label -- only
            # on a verified match, like every other stage-specific
            # fact. Restated verbatim (raw client values; never pixel
            # inference).
            for o in combat_obs:
                lbl = o.get("label")
                if lbl and stem.endswith(str(lbl)):
                    entry["combat_observation"] = {
                        "label": lbl,
                        "mode": o.get("mode"),
                        "hp_raw": o.get("hp_raw"),
                        "maxhp_raw": o.get("maxhp_raw"),
                        "presents": o.get("presents"),
                        "unit": o.get("unit"),
                        "combat_sha256":
                            run_log["combat"].get("sha256"),
                    }
                    break
            if observations:
                for o in observations:
                    op = resolve_under(root, str(o.get("path")))
                    try:
                        covered = op.resolve() == p.resolve()
                    except OSError:
                        covered = False
                    if covered and o.get("sha256") == entry["current_sha256"]:
                        entry["visual_observation"] = {
                            "path": str(o.get("path")),
                            "sha256": o.get("sha256"),
                            "text": o.get("manual_visual_observation"),
                            "review_sha256": (review or {}).get("sha256"),
                        }
                        break
            # run-log adapter: the run's own visual review names this
            # file (exact file-name equality), attached only when the
            # entry is a verified match; the observation strings
            # themselves stay at stage level (their format pairs no
            # per-image hashes, so no per-image pairing is inferred).
            if run_review_names and p.name in run_review_names:
                entry["run_review"] = {"named": p.name,
                                       "review_sha256":
                                           run_review.get("sha256")}
        entries.append(entry)
    return entries, len(shots)


# ---------------------------------------------------------------- stages ----

def load_stage(label: str, evidence_path: Path, root: Path,
               max_images: int, max_embed: int) -> dict:
    """Load one gallery stage: its facts and its classified entries.
    Never raises; problems are recorded on the stage and labelled."""
    stage = {
        "label": label,
        "kind": None,
        "run_label": evidence_path.parent.name,
        "evidence_path": str(evidence_path),
        "evidence_sha256": None,
        "sibling": None,
        "facts": None,
        "facts_note": None,
        "problem": None,
        "entries": [],
        "total": 0,
        "attempts": [],
        "limits": None,
        "reports": {},
        "review": None,
    }
    ev_sha, _ = sha256_file(evidence_path)
    stage["evidence_sha256"] = ev_sha
    if not evidence_path.is_file():
        stage["problem"] = "missing evidence"
        return stage
    data, err = read_json(evidence_path)
    if err is not None:
        stage["problem"] = err
        return stage
    if is_manifest(data):
        stage["kind"] = "manifest"
        run_dir = evidence_path.parent
        sibling = run_dir / "evidence.json"
        if sibling.is_file():
            sib_sha, _ = sha256_file(sibling)
            sib, serr = read_json(sibling)
            if serr is not None or not isinstance(sib, dict):
                stage["facts_note"] = ("sibling evidence.json exists but is "
                                       "unreadable; run facts are limited")
            else:
                stage["facts"] = evidence_summary(sib)
                stage["sibling"] = {"path": str(sibling), "sha256": sib_sha}
        if stage["facts"] is None and stage["facts_note"] is None:
            # Attempt-facts adapter (w24 layout): the manifest lives in a
            # per-attempt subdirectory of a run-record evidence.json.
            parent_rec = run_dir.parent / "evidence.json"
            if parent_rec.is_file() and parent_rec != sibling:
                pdata, perr = read_json(parent_rec)
                if perr is None and is_run_record(pdata):
                    stem = (run_dir.name[:-4] if run_dir.name.endswith("-png")
                            else run_dir.name)
                    rec = next((r for r in pdata if r.get("run") == stem), None)
                    if rec is not None:
                        psha, _ = sha256_file(parent_rec)
                        att = attempt_summary(rec)
                        att["attempt"] = stem
                        att["run_record"] = {"path": str(parent_rec),
                                             "sha256": psha}
                        att["report"] = attempt_report_facts(
                            run_dir.parent, stem)
                        att["limits"] = run_record_limits(run_dir.parent)
                        att["world_note"] = ("state rows are restated from "
                                             "the attempt record; they are "
                                             "observer reads, not pixel "
                                             "inference")
                        stage["facts"] = att
                        stage["sibling"] = {"path": str(parent_rec),
                                            "sha256": psha,
                                            "kind": "run-record"}
                    else:
                        stage["facts_note"] = (
                            f"parent run record {parent_rec} has no "
                            f"attempt named {stem!r}; run facts are limited")
        if stage["facts"] is None and stage["facts_note"] is None:
            # Run-log facts adapter (w26/w29 layout): neither the
            # manifest's own directory nor its parent run directory
            # publishes an evidence.json; the owning run's own
            # verification log, its own visual review and its own
            # sealed artifact manifest are restated verbatim instead
            # -- read-only and hash-verified.
            facts = (run_log_facts(run_dir)
                     or run_log_facts(run_dir.parent))
            if facts is not None:
                stage["facts"] = facts
        if stage["facts"] is None and stage["facts_note"] is None:
            stage["facts_note"] = ("no sibling evidence.json in this run "
                                   "directory; the manifest alone records no "
                                   "run status, so no world-frame or "
                                   "boot-status claim is made here")
        stage["review"] = load_visual_review(run_dir)
        stage["entries"], stage["total"] = build_manifest_entries(
            data, root, max_images, max_embed,
            facts=stage["facts"], review=stage["review"])
    elif is_run_record(data):
        stage["kind"] = "run-record"
        stage["attempts"] = [attempt_summary(r) for r in data]
        stage["limits"] = run_record_limits(evidence_path.parent)
        stage["reports"] = {att["run"]: attempt_report_facts(
            evidence_path.parent, att["run"]) for att in stage["attempts"]}
        stage["review"] = load_visual_review(evidence_path.parent)
        stage["facts_note"] = (
            "this run record embeds no captured images; its per-attempt "
            "records, sealed runner reports and LIMIT lines are restated "
            "verbatim below, failures included")
    elif isinstance(data, dict) and isinstance(data.get("artifacts"), dict) \
            and data["artifacts"]:
        stage["kind"] = "artifacts"
        stage["facts"] = evidence_summary(data)
        stage["entries"], stage["total"] = build_artifacts_entries(
            data, root, max_images, max_embed)
        if stage["total"] == 0:
            stage["problem"] = ("evidence records no PNG artifacts; nothing "
                                "to gallery (no image is ever synthesized)")
    else:
        stage["problem"] = ("evidence is neither an artifacts object nor a "
                            "screenshots manifest")
    return stage


# -------------------------------------------------------------- render ----

BADGE = {
    "match": ("match", "current tree matches evidence"),
    "drifted": ("drift", "DRIFTED: current bytes differ from evidence"),
    "missing": ("miss", "MISSING from the current tree"),
    "not-png": ("miss", "NOT A PNG: signature/IHDR check failed"),
    "too-large": ("miss", "TOO LARGE to embed (bound reached)"),
    "missing-source": ("miss",
                       "SOURCE UNPROVEN: frozen source capture missing or "
                       "unrecorded; image not shown"),
    "stale-source": ("stale-src",
                     "STALE SOURCE: frozen source bytes differ from the "
                     "manifest record; image not shown"),
}

SRC_BADGE = {
    "match": ("match", "match"),
    "stale-source": ("stale-src", "STALE (bytes differ from record)"),
    "missing-source": ("miss", "missing/unrecorded"),
}


def run_record_banner(stage: dict) -> str:
    """Evidence-driven banner for a run-record stage: facts only, no
    images, failures kept visible, no boot-status claim."""
    n = len(stage.get("attempts") or [])
    limits = stage.get("limits") or {}
    text = (f"This run record embeds no captured images. All {n} "
            "attempt records below are restated verbatim -- including "
            "failed attempts (an attempt with no guest input executed is "
            "labelled, never hidden) -- together with each attempt's "
            "sealed runner report and this run's own LIMIT lines")
    if limits.get("limits"):
        text += (", so the recorded limitations (failed full-state "
                 "replay, reload from saved files with a fresh registry, "
                 "runner strict=false guest-exit) stay visible next to "
                 "the picture stages")
    text += (". No newer boot status is claimed and no boot/canonical "
             "ownership is asserted by this gallery.")
    return text


def attempt_banner(facts: dict) -> str:
    """Evidence-driven banner for a manifest stage whose facts come from
    one attempt record of a parent run record. Restates that record
    verbatim and keeps the limitations of stage-specific facts explicit."""
    att = facts.get("attempt")
    rc = facts.get("rc")
    line = facts.get("blocker_line") or "none recorded"
    inp = facts.get("input") or "n/a"
    rep = facts.get("report") or {}
    text = (f"This stage restates one attempt record ({att}, rc={rc}, "
            f"first blocker {line}, input: {inp}) from its run's "
            "run-record evidence, verbatim. ")
    if rep.get("status"):
        text += (f"The attempt's sealed runner report records status "
                 f"\"{rep['status']}\"")
        if rep.get("scope"):
            text += f" with scope \"{rep['scope']}\""
        text += (" -- restated verbatim; a guest-exit status is an "
                 "observed exit, not a strict pass. ")
    text += ("Movement and dialogue facts come only from the run's own "
             "recorded state rows and its own visual-review observations "
             "restated under matching images; visual differences between "
             "captures (for example rain) are weather, not movement "
             "proof. No newer boot status is claimed.")
    return text


def run_log_banner(facts: dict) -> str:
    """Evidence-driven banner for a manifest stage whose facts come
    from the run-log adapter: the owning run's own published files,
    restated verbatim, with the failed-history annotation kept
    explicit."""
    rl = facts
    npass = len(rl.get("pass_lines") or [])
    nlim = len(rl.get("limits") or [])
    if rl.get("verify_log") and rl.get("review") and rl.get("seal"):
        text = (f"This stage's run facts come from the owning run's own "
                f"published files, restated verbatim and hash-verified: "
                f"its verification log ({npass} PASS and {nlim} LIMIT "
                "lines), its own visual review and its own sealed "
                "artifact manifest; the run directory publishes no "
                "evidence.json and none is invented. ")
    else:
        have = []
        if rl.get("verify_log"):
            have.append(f"its verification log ({npass} PASS and {nlim} "
                        "LIMIT lines)")
        if rl.get("review"):
            have.append("its own visual review")
        if rl.get("seal"):
            have.append("its own sealed artifact manifest")
        text = (f"This stage's run facts come from the owning run's own "
                f"published files, restated verbatim and hash-verified: "
                + ("; ".join(have) if have else
                   "none specific to this run directory")
                + "; the run directory publishes no evidence.json and "
                  "none is invented, and a file it does not publish is "
                  "said so plainly rather than improvised. ")
    pl = rl.get("parent_log")
    if pl:
        text += (f"The run directory publishes no verification log of "
                 f"its own; {len(pl.get('lines') or [])} lines of the "
                 "parent task's shared verification log that name this "
                 "run exactly are restated verbatim (sibling-route "
                 "lines and lines naming no run are not attached to "
                 "this stage). ")
    pr = rl.get("parent_review")
    if pr:
        text += ("The parent task's shared visual review (a plain-text "
                 "file that may cover several sibling routes and pairs "
                 "no per-image hashes) is restated verbatim at stage "
                 "level; nothing in it is attached to individual "
                 "images. ")
    cr = rl.get("combat")
    if cr:
        pct = cr.get("normalized_health_percent")
        text += (f"The run's own validated combat record "
                 f"({Path(cr['path']).name}, restated verbatim and "
                 "hash-verified"
                 + (", covered by the run's own immutable artifact "
                    "seal" if cr.get("seal_covered") else "")
                 + f") classifies this stage: "
                 f"\"{cr.get('classification')}\". ")
        if cr.get("all_observations_match_target"):
            text += (f"All {len(cr.get('observations') or [])} of its "
                     "recorded target observations resolve to the "
                     "record's one target identity; ")
        if pct:
            text += ("its normalized client health sequence is "
                     f"{pct} (client-normalized values restated from "
                     "the record, never read from pixels), with "
                     "persisted experience "
                     f"{cr.get('experience_before')} -> "
                     f"{cr.get('experience_after')} in its own "
                     "checksum-validated save. ")
        lims = cr.get("limitations") or []
        if lims:
            text += ("The record's own limitations are restated "
                     "verbatim below: this is one validated "
                     "client-observed deliberate attack, not a general "
                     "combat-system acceptance, and this record claims "
                     "no second-session reload of the combat save -- "
                     "where this gallery also stages a later boot "
                     "owner's distinct verified reload run, that "
                     "stage's own recorded scope applies and this "
                     "record's own limitations stay unchanged. ")
    ortx = rl.get("own_review")
    if ortx:
        text += ("The run's own plain-text visual review (a file that "
                 "pairs no per-image hashes) is restated verbatim at "
                 "stage level; nothing in it is attached to individual "
                 "images. ")
    text += ("The older w24 run-record stage in this gallery keeps its "
             "own recorded failed full-state replay ('no guest input "
             "executed') and its LIMIT lines verbatim and unchanged; "
             "where this run's own PASS lines record a later full-state "
             "reload cycle, that is distinct evidence from a different "
             "run annotating -- not upgrading or erasing -- the older "
             "failure. ")
    text += ("A guest-exit or strict=false status is an observed exit, "
             "not a pass; no newer boot status is claimed and no "
             "boot/canonical ownership is asserted by this gallery.")
    return text


def stage_banner(facts: dict | None) -> str:
    """Evidence-driven status paragraph for one stage. Never upgrades."""
    if facts is not None and facts.get("attempt"):
        return attempt_banner(facts)
    if facts is not None and facts.get("run_log"):
        return run_log_banner(facts)
    if facts is None:
        return ("This stage's manifest alone records no run status, so no "
                "world-frame or boot-status claim is made from it; only "
                "hash-verified captured images are shown.")
    wfo = facts.get("world_frame_observed")
    ffb = facts.get("final_frame_bytes")
    review = facts.get("visual_review")
    if wfo is True or (isinstance(ffb, int) and ffb > 0):
        text = ("A world frame was observed in this frozen run: the final "
                f"framebuffer was {ffb} bytes. ")
        if review:
            text += (f"The run's own visual review, restated verbatim: "
                     f"\"{review}\". ")
        text += ("This is evidence of world entry only -- not movement, "
                 "combat, save/reload or gameplay-completeness proof, and "
                 "visual differences between captures (for example rain) "
                 "are weather, not movement proof. Status and blocker are "
                 "restated verbatim; no newer boot status is claimed.")
        return text
    return ("No world frame exists: the captured run's final framebuffer "
            f"was {ffb} bytes and its post-create captures never executed. "
            "This page restates frozen evidence only and makes no claim "
            "about any newer boot status.")


def facts_rows(stage: dict) -> list[tuple[str, str]]:
    facts = stage["facts"]
    rows = [
        ("stage label", stage["label"]),
        ("source run", stage["run_label"]),
        ("evidence kind", stage["kind"] or "unavailable"),
        ("evidence file", stage["evidence_path"]),
        ("evidence sha256", stage["evidence_sha256"] or "unreadable"),
    ]
    if stage.get("sibling"):
        rows.append(("sibling run evidence",
                     f"{stage['sibling']['path']} "
                     f"sha256={stage['sibling']['sha256']}"))
    if facts is None:
        rows.append(("run facts", stage["facts_note"] or "not available"))
        return rows
    rep = facts.get("accepted_report")
    rows += [
        ("accepted report",
         f"{rep['path']} sha256={rep['sha256']}" if rep else "n/a"),
        ("evidence status", str(facts["status"])),
        ("first blocker", facts["blocker_line"] or "none recorded"),
        ("loader", facts["loader"] or "n/a"),
        ("stats", ", ".join(f"{k} {v}" for k, v in facts["stats"].items())
         or "n/a"),
        ("input", facts["input"] or "n/a"),
        ("initial saves", "; ".join(
            f"{s['path']} len={s['length']} checksum={s['checksum']}"
            for s in facts["initial_saves"]) or "none recorded"),
        ("canonical library", facts["canonical_library_sha256"] or "n/a"),
        ("screenshots manifest sha256",
         facts["screenshots_manifest_sha256"] or "not recorded"),
        ("visual review (verbatim)", facts["visual_review"] or "not recorded"),
        ("world frame observed", "not recorded"
         if facts["world_frame_observed"] is None
         else str(facts["world_frame_observed"])),
        ("final frame bytes", "not recorded"
         if facts["final_frame_bytes"] is None
         else str(facts["final_frame_bytes"])),
        ("measured live drift (as recorded)",
         ", ".join(facts["measured_live_drift"]) or "none recorded"),
    ]
    return rows


def attempt_facts_rows(stage: dict) -> list[tuple[str, str]]:
    """Facts rows for a manifest stage whose facts come from one attempt
    record of a parent run record (attempt-facts adapter)."""
    facts = stage["facts"]
    rows = [
        ("stage label", stage["label"]),
        ("source run", stage["run_label"]),
        ("evidence kind", stage["kind"] or "unavailable"),
        ("evidence file", stage["evidence_path"]),
        ("evidence sha256", stage["evidence_sha256"] or "unreadable"),
        ("parent run record",
         f"{facts['run_record']['path']} "
         f"sha256={facts['run_record']['sha256']}"),
        ("attempt (restated verbatim)", str(facts["attempt"])),
        ("attempt rc", str(facts["rc"])),
        ("first blocker", facts["blocker_line"] or "none recorded"),
        ("stats", ", ".join(f"{k} {v}" for k, v in facts["stats"].items())
         or "none recorded"),
        ("input", facts["input"] or "n/a"),
    ]
    rep = facts.get("report") or {}
    if rep.get("path"):
        rows.append(("sealed runner report",
                     f"status={rep.get('status')} scope="
                     f"\"{rep.get('scope')}\" sha256={rep.get('sha256')}"))
    for w in facts["world"]:
        rows.append((f"state row {w['label']}",
                     f"x_tile={w['x_tile']} y_tile={w['y_tile']} "
                     f"mode={w['mode']} presents={w['presents']} "
                     "(observer read, restated verbatim)"))
    for s in facts["saves"]:
        rows.append(("save record",
                     f"{Path(s['path']).name if s['path'] else '?'} "
                     f"name={s['name']} size={s['size']} "
                     f"checksum={s['checksum']}"))
    if stage.get("review"):
        rows.append(("visual review (read-only source)",
                     f"{stage['review']['path']} "
                     f"sha256={stage['review']['sha256']}"))
    limits = facts.get("limits") or {}
    if limits.get("limits"):
        for ln in limits["limits"]:
            rows.append(("verification log LIMIT (verbatim)", ln))
        rows.append(("verification log sha256", limits.get("sha256")
                     or "unreadable"))
    elif limits.get("note"):
        rows.append(("verification log", limits["note"]))
    return rows


def run_log_facts_rows(stage: dict) -> list[tuple[str, str]]:
    """Facts rows for a manifest stage whose facts come from the
    run-log adapter: the owning run's own verification log, visual
    review and sealed artifact manifest, restated verbatim."""
    rl = stage["facts"] or {}
    rows = [
        ("stage label", stage["label"]),
        ("source run", stage["run_label"]),
        ("evidence kind", stage["kind"] or "unavailable"),
        ("evidence file", stage["evidence_path"]),
        ("evidence sha256", stage["evidence_sha256"] or "unreadable"),
        ("run facts source",
         "owning run's own published files (no evidence.json in the run "
         "directory; none invented)"),
    ]
    vl = rl.get("verify_log") or {}
    if vl:
        rows.append(("verification log (read-only source)",
                     f"{vl.get('path')} sha256={vl.get('sha256')}"))
        for ln in rl.get("pass_lines") or []:
            rows.append(("verification log PASS (verbatim)", ln))
        for ln in rl.get("limits") or []:
            rows.append(("verification log LIMIT (verbatim)", ln))
    else:
        rows.append(("verification log",
                     "no verify-final.log in the run directory"))
    review = rl.get("review") or {}
    if review:
        rows.append(("visual review (read-only source)",
                     f"{review.get('path')} sha256={review.get('sha256')}"))
        for name in review.get("reviewed") or []:
            rows.append(("visual review names (verbatim)", name))
        for s in review.get("observations") or []:
            rows.append(("visual review observation (verbatim)", s))
        if review.get("observed"):
            rows.append(("visual review (verbatim)", review["observed"]))
        if review.get("acceptance"):
            rows.append(("visual review acceptance (verbatim)",
                         review["acceptance"]))
        for s in review.get("not_claimed") or []:
            rows.append(("visual review not_claimed (verbatim)", s))
    seal = rl.get("seal") or {}
    if seal:
        rows.append(("sealed artifact manifest (read-only source)",
                     f"{seal.get('path')} sha256={seal.get('sha256')} "
                     f"entries={seal.get('entries')}"))
        if seal.get("canonical_library_sha256"):
            rows.append(("canonical library (run's own seal)",
                         str(seal["canonical_library_sha256"])))
    pl = rl.get("parent_log") or {}
    if pl:
        rows.append(("parent verification log (read-only source; only "
                     "lines naming this run)",
                     f"{pl.get('path')} sha256={pl.get('sha256')}"))
        for ln in pl.get("lines") or []:
            kind = ln.split(" ", 1)[0]
            rows.append((f"parent verification log {kind} (verbatim)",
                         ln))
    cr = rl.get("combat") or {}
    if cr:
        rows.append(("validated combat record (read-only source)",
                     f"{cr.get('path')} sha256={cr.get('sha256')}"))
        if cr.get("seal_path"):
            rows.append(("combat record artifact-seal coverage",
                         f"{cr.get('seal_path')} sha256="
                         f"{cr.get('seal_sha256')} covered="
                         f"{cr.get('seal_covered')} (seal entry "
                         "restated, not live-reverified)"))
        rows.append(("combat classification (verbatim)",
                     str(cr.get("classification"))))
        tgt = cr.get("target") or {}
        if tgt:
            rows.append(("combat target identity (verbatim)",
                         "unit={} type={} id={} class={} name={} "
                         "path={} statlist={}".format(
                             tgt.get("unit"), tgt.get("type"),
                             tgt.get("id"), tgt.get("class"),
                             tgt.get("visible_name"), tgt.get("path"),
                             tgt.get("statlist"))))
        for o in cr.get("observations") or []:
            rows.append((f"combat observation {o.get('label')}",
                         "unit={} mode={} hp_raw={} maxhp_raw={} "
                         "presents={} (owner record, restated "
                         "verbatim)".format(
                             o.get("unit"), o.get("mode"),
                             o.get("hp_raw"), o.get("maxhp_raw"),
                             o.get("presents"))))
        if cr.get("normalized_health_percent"):
            rows.append(("combat normalized health percent (verbatim)",
                         str(cr["normalized_health_percent"])))
        rows.append(("combat persisted experience / save sizes",
                     "experience {} -> {}; save bytes {} -> {}".format(
                         cr.get("experience_before"),
                         cr.get("experience_after"),
                         cr.get("save_bytes_before"),
                         cr.get("save_bytes_after"))))
        for s in cr.get("limitations") or []:
            rows.append(("combat record limitation (verbatim)", s))
    ortx = rl.get("own_review") or {}
    if ortx:
        rows.append(("run's own plain-text visual review (read-only "
                     "source; pairs no per-image hashes; stage-level "
                     "only)",
                     f"{ortx.get('path')} sha256={ortx.get('sha256')}"))
        for ln in ortx.get("lines") or []:
            rows.append(("run's own visual review (verbatim)", ln))
    pr = rl.get("parent_review") or {}
    if pr:
        rows.append(("parent shared visual review (read-only source; "
                     "may cover sibling routes; stage-level only)",
                     f"{pr.get('path')} sha256={pr.get('sha256')}"))
        for ln in pr.get("lines") or []:
            rows.append(("parent shared visual review (verbatim)", ln))
    return rows


def run_record_rows(stage: dict) -> list[tuple[str, str]]:
    """Facts rows for a run-record stage: every attempt restated
    verbatim, failures included, plus hash-verified sealed runner
    reports and the run's own LIMIT lines."""
    rows = [
        ("stage label", stage["label"]),
        ("source run", stage["run_label"]),
        ("evidence kind", "run-record (no images embedded)"),
        ("evidence file", stage["evidence_path"]),
        ("evidence sha256", stage["evidence_sha256"] or "unreadable"),
    ]
    if stage.get("review"):
        rows.append(("visual review (read-only source)",
                     f"{stage['review']['path']} "
                     f"sha256={stage['review']['sha256']}"))
    limits = stage.get("limits") or {}
    for att in stage["attempts"]:
        name = att["run"]
        stats = ", ".join(f"{k} {v}" for k, v in att["stats"].items()) or "none"
        rows.append((f"attempt {name}",
                     f"rc={att['rc']}; first blocker "
                     f"{att['blocker_line'] or 'none recorded'}; "
                     f"stats: {stats}; input: {att['input'] or 'n/a'}"))
        for w in att["world"]:
            rows.append((f"attempt {name} state row {w['label']}",
                         f"x_tile={w['x_tile']} y_tile={w['y_tile']} "
                         f"mode={w['mode']} presents={w['presents']} "
                         "(observer read, restated verbatim)"))
        for s in att["saves"]:
            rows.append((f"attempt {name} save",
                         f"{Path(s['path']).name if s['path'] else '?'} "
                         f"name={s['name']} size={s['size']} "
                         f"checksum={s['checksum']}"))
        rep = (stage.get("reports") or {}).get(name)
        if rep and rep.get("path"):
            rows.append((f"attempt {name} sealed runner report",
                         f"status={rep.get('status')} scope="
                         f"\"{rep.get('scope')}\" sha256={rep.get('sha256')}"))
    if limits.get("limits"):
        for ln in limits["limits"]:
            rows.append(("verification log LIMIT (verbatim)", ln))
        rows.append(("verification log sha256", limits.get("sha256")
                     or "unreadable"))
    elif limits.get("note"):
        rows.append(("verification log", limits["note"]))
    return rows


def render_stage(out, stage: dict) -> None:
    e = html.escape
    out.append(f"<section>\n<h2>Stage: {e(stage['label'])}</h2>\n")
    if stage["problem"] is not None and not stage["entries"]:
        out.append(f"<p class=\"banner\"><strong>Stage not shown: "
                   f"{e(stage['problem'])}.</strong> Nothing is synthesized "
                   "to fill this gap; the missing or unreadable evidence is "
                   "labelled here instead.</p>\n</section>\n")
        return
    if stage["kind"] == "run-record":
        out.append(f"<p class=\"banner\">{e(run_record_banner(stage))}"
                   "</p>\n")
        out.append("<table>\n")
        for k, v in run_record_rows(stage):
            out.append(f"<tr><th>{e(k)}</th><td class=\"mono\">{e(v)}"
                       "</td></tr>\n")
        out.append("</table>\n")
        out.append("<p>0 captured images in this stage: a run record "
                   "embeds none. Per-attempt picture stages are separate "
                   "labelled stages, each hash-verified against its own "
                   "PNG manifest and frozen source captures.</p>\n")
        out.append("</section>\n")
        return
    out.append(f"<p class=\"banner\">{e(stage_banner(stage['facts']))}</p>\n")
    out.append("<table>\n")
    facts = stage["facts"] or {}
    if facts.get("attempt"):
        rows = attempt_facts_rows(stage)
    elif facts.get("run_log"):
        rows = run_log_facts_rows(stage)
    else:
        rows = facts_rows(stage)
    for k, v in rows:
        out.append(f"<tr><th>{e(k)}</th><td class=\"mono\">{e(v)}</td></tr>\n")
    out.append("</table>\n")
    n = len(stage["entries"])
    out.append(f"<p>{n} captured image(s) shown of {stage['total']} recorded "
               f"in this stage's evidence.</p>\n")
    for ent in stage["entries"]:
        badge_cls, badge = BADGE[ent["state"]]
        out.append("<figure>\n")
        if ent["data_uri"]:
            out.append(f"<img src=\"{ent['data_uri']}\" "
                       f"alt=\"{e(ent['path'])}\">\n")
        else:
            out.append(f"<p><em>No image shown for this entry "
                       f"({e(badge)}).</em></p>\n")
        cur = (ent["current_sha256"] if ent["current_sha256"]
               else ent["hash_note"] or "n/a")
        captured = (ent["recorded_sha256"] if ent["recorded_sha256"]
                    else "not recorded")
        dims = (f"{ent['width']}&times;{ent['height']}"
                if ent["width"] else "dimensions unavailable")
        out.append(
            f"<figcaption><strong>{e(ent['path'])}</strong>"
            f"<br>{e(ent['caption'])}<br>\n"
            f"captured (frozen run evidence): <span class=\"mono\">"
            f"{e(captured)}</span>"
            f" &middot; {dims}"
            f" &middot; {e(str(ent['size'])) if ent['size'] is not None else '?'}"
            " bytes"
            f" &middot; mtime {e(ent['mtime_utc'] or 'n/a')}\n")
        if ent.get("source") is not None:
            s_cls, s_badge = SRC_BADGE.get(
                ent["source"]["state"], ("miss", ent["source"]["state"]))
            s_cur = (ent["source"]["current_sha256"]
                     if ent["source"]["current_sha256"]
                     else ent["source"]["hash_note"] or "n/a")
            out.append(
                f"<br>source (frozen capture): <span class=\"mono\">"
                f"{e(ent['source']['path'] or 'not recorded')}</span>"
                f" current <span class=\"{s_cls}\">{e(s_badge)}</span>"
                f" <span class=\"mono\">{e(str(s_cur))}</span>"
                f" &middot; pixel_exact={e(str(ent['pixel_exact']))}\n")
        if ent.get("world_row"):
            w = ent["world_row"]
            out.append(
                f"<br>state row (verbatim from the attempt record): "
                f"<span class=\"mono\">{e(str(w.get('label')))}</span>"
                f" x_tile={e(str(w.get('x_tile')))}"
                f" y_tile={e(str(w.get('y_tile')))}"
                f" mode={e(str(w.get('mode')))}"
                f" presents={e(str(w.get('presents')))}"
                " (observer read, not pixel inference)\n")
        if ent.get("parent_state_row"):
            w = ent["parent_state_row"]
            out.append(
                "<br>state row (verbatim STATE line from the parent "
                "verification log, naming this run): "
                f"<span class=\"mono\">{e(str(w.get('text')))}</span>"
                " (observer read, not pixel inference)\n")
        if ent.get("combat_observation"):
            co = ent["combat_observation"]
            out.append(
                "<br>combat observation (verbatim from the run's own "
                "validated combat record, hash-gated to this verified "
                "capture; record sha256 <span class=\"mono\">"
                f"{e(str(co.get('combat_sha256')))}</span>): "
                f"label=<span class=\"mono\">{e(str(co.get('label')))}"
                f"</span> unit={e(str(co.get('unit')))}"
                f" mode={e(str(co.get('mode')))}"
                f" hp_raw={e(str(co.get('hp_raw')))}"
                f" maxhp_raw={e(str(co.get('maxhp_raw')))}"
                f" presents={e(str(co.get('presents')))}"
                " (owner-record read, not pixel inference)\n")
        if ent.get("visual_observation"):
            vo = ent["visual_observation"]
            out.append(
                f"<br>visual observation (verbatim from visual-review.json, "
                f"sha256 <span class=\"mono\">"
                f"{e(str(vo.get('review_sha256')))}</span>): "
                f"&ldquo;{e(str(vo.get('text')))}&rdquo;\n")
        if ent.get("run_review"):
            rr = ent["run_review"]
            out.append(
                f"<br>named by the run's own visual review (verbatim file "
                f"name, hash-gated to this verified capture; review sha256 "
                f"<span class=\"mono\">"
                f"{e(str(rr.get('review_sha256')))}</span>)\n")
        out.append(
            f"<br>current (live tree): <span class=\"{badge_cls}\">{e(badge)}"
            f"</span> <span class=\"mono\">{e(str(cur))}</span>"
            f"</figcaption>\n</figure>\n")
    out.append("</section>\n")


def render_html(model: dict) -> str:
    e = html.escape
    out = []
    out.append(
        "<!doctype html>\n<html lang=\"en\">\n<head>\n"
        "<meta charset=\"utf-8\">\n"
        f"<title>{e(model['title'])}</title>\n"
        "<style>\n"
        "body{font-family:sans-serif;margin:2rem;max-width:60rem;"
        "color:#1a1a1a;background:#fafafa}\n"
        ".banner{border:2px solid #b36b00;background:#fff3e0;padding:"
        ".75rem 1rem;border-radius:4px}\n"
        "table{border-collapse:collapse;margin:.5rem 0}"
        "td,th{border:1px solid #ccc;padding:.25rem .5rem;text-align:left;"
        "font-size:.85rem;vertical-align:top}\n"
        "th{background:#eee}code,.mono{font-family:monospace;"
        "font-size:.8rem;word-break:break-all}\n"
        "figure{margin:1.5rem 0;background:#fff;border:1px solid #ccc;"
        "padding:.75rem;border-radius:4px}\n"
        "img{max-width:100%;height:auto;border:1px solid #999;"
        "image-rendering:auto}\n"
        "figcaption{font-size:.8rem;margin-top:.5rem;line-height:1.5}\n"
        ".match{color:#0a6b0a;font-weight:bold}.drift{color:#b00000;"
        "font-weight:bold}.miss{color:#b00000;font-weight:bold}\n"
        ".stale-src{color:#b00000;font-weight:bold}\n"
        "footer{font-size:.75rem;color:#555;margin-top:2rem}\n"
        "</style>\n</head>\n<body>\n")
    out.append(f"<h1>{e(model['title'])}</h1>\n")
    out.append(
        "<p class=\"banner\">Real captured images only &mdash; no generated "
        "mockups, no placeholders. Every screenshot is embedded "
        "byte-for-byte from its frozen run and never altered. Stages are "
        "labelled; historical stages are older evidence kept for context, "
        "not re-runs. <strong>Nothing on this page claims that gameplay is "
        "complete</strong>, and each stage restates its own frozen status "
        "verbatim with no claim about any newer boot status.</p>\n")

    if model.get("multi"):
        out.append("<h2>Stages</h2>\n<table>\n"
                   "<tr><th>stage</th><th>source run</th><th>evidence</th>"
                   "<th>status</th><th>blocker</th><th>images</th></tr>\n")
        for st in model["stages"]:
            facts = st["facts"]
            if st["kind"] == "run-record":
                status = "run record (no images)"
                blocker = "per-attempt rows in the stage"
            elif facts and facts.get("attempt"):
                status = f"attempt rc={facts.get('rc')}"
                blocker = facts.get("blocker_line") or "none recorded"
            elif facts and facts.get("run_log"):
                status = ("run facts via parent verification log (no "
                          "evidence.json)" if facts.get("parent_log")
                          else "run verification log (no evidence.json)")
                lims = facts.get("limits") or []
                blocker = lims[0] if lims else "none recorded"
            else:
                status = str(facts["status"]) if facts else "not available"
                blocker = (facts["blocker_line"] if facts
                           else st["problem"] or "not available")
            shown = (f"{len(st['entries'])} of {st['total']}"
                     if st["kind"] in ("manifest", "artifacts") else "0")
            out.append(
                f"<tr><td>{e(st['label'])}</td><td>{e(st['run_label'])}</td>"
                f"<td class=\"mono\">{e(st['evidence_path'])}</td>"
                f"<td>{e(status)}</td><td class=\"mono\">{e(blocker)}</td>"
                f"<td>{e(shown)}</td></tr>\n")
        out.append("</table>\n")

    for stage in model["stages"]:
        render_stage(out, stage)

    out.append(
        "<h2>Boundaries</h2>\n<ul>\n"
        "<li>All images are real frames captured by frozen runs and "
        "hash-checked against their evidence records (and, for manifests, "
        "against their frozen source captures). No generated mockups or "
        "recreations are included, and none should be inferred; a missing, "
        "drifted or stale entry is labelled, never replaced.</li>\n"
        "<li>Screenshots are embedded byte-for-byte and never altered or "
        "re-rendered by this tool.</li>\n"
        "<li>Stages are labelled; historical stages are superseded evidence "
        "kept for context. A recorded world frame proves world entry only: "
        "no movement, combat, save/reload or gameplay-completeness claim is "
        "made, and visual differences between captures (for example rain) "
        "are weather, not movement proof.</li>\n"
        "<li>Attempt records and their failures are restated verbatim, "
        "never summarized away: an attempt whose record shows rc=2 with no "
        "guest input executed (a failed full-state replay before guest "
        "execution) is labelled as recorded, and a runner report status of "
        "guest-exit is an observed exit through the adapter, not a strict "
        "pass. When the owning run published LIMIT lines, they are restated "
        "word-for-word (for example: reload uses saved files with a fresh "
        "registry; registry/settings persistence is excluded).</li>\n"
        "<li>Stage-specific facts are evidence-bound: movement and dialogue "
        "wording appears only where the run's own state rows and its own "
        "hash-matched visual-review observations cover the exact image; "
        "they are restated, never inferred from pixels.</li>\n"
        "<li>Run-log stages restate the owning run's own published files "
        "(verification-log PASS/LIMIT lines, its string-observation visual "
        "review, its sealed artifact manifest) verbatim and hash-verified; "
        "where a run directory publishes no evidence.json, none is "
        "invented. The older recorded full-state-replay failure stays "
        "verbatim in its own stage: a later run's own PASS lines are "
        "distinct-run evidence annotating, never upgrading or erasing, "
        "that failure.</li>\n"
        "<li>Combat facts come only from a run's own validated combat "
        "record (combat-result.json), restated verbatim and hash-verified "
        "and, where the run's own immutable artifact seal covers it, "
        "seal-validated against the run's own seal entry. Normalized "
        "client health and persisted experience are owner-record reads, "
        "never pixel inference; a stage with such a record claims one "
        "recorded deliberate attack, never a general combat-system "
        "acceptance, and makes no second-session combat-save reload "
        "claim (a verified reload would be its own boot owner's "
        "distinct evidence).</li>\n"
        "<li>Each stage's evidence status is restated verbatim; this "
        "gallery does not claim any newer boot status or recovery "
        "progress.</li>\n"
        "<li>The tool is read-only over its inputs; the only files it "
        "writes are this page and index.json in its own output directory."
        "</li>\n</ul>\n")
    out.append(f"<footer>Generated {e(model['generated_utc'])} by "
               "tools/fleet_progress_gallery.py (inputs untouched).</footer>\n")
    out.append("</body>\n</html>\n")
    return "".join(out)


def slim_entry(ent: dict) -> dict:
    return {k: v for k, v in ent.items() if k != "data_uri"}


def slim_stage(stage: dict) -> dict:
    slim = {k: v for k, v in stage.items() if k != "entries"}
    slim["entries"] = [slim_entry(ent) for ent in stage["entries"]]
    return slim


def index_model(model: dict) -> dict:
    """Machine-readable index: same facts, no embedded image bytes."""
    if not model.get("multi"):
        slim = {k: v for k, v in model.items()
                if k not in ("entries", "stages")}
        slim["entries"] = [slim_entry(ent) for ent in model["entries"]]
        return slim
    slim = {k: v for k, v in model.items() if k != "stages"}
    slim["stages"] = [slim_stage(st) for st in model["stages"]]
    return slim


# ---------------------------------------------------------------- main ----

def main(argv=None) -> int:
    ap = argparse.ArgumentParser(
        description="Build the bounded read-only progress image gallery "
                    "from frozen boot evidence (real captured images only; "
                    "stages supported).")
    ap.add_argument("--evidence", default=None, type=Path,
                    help=f"single evidence.json (default: {DEFAULT_EVIDENCE}; "
                         "ignored when --stage is used)")
    ap.add_argument("--stage", action="append", default=[],
                    metavar="LABEL=PATH",
                    help="one gallery stage: label plus evidence file "
                         "(artifacts evidence.json or screenshots.json "
                         "manifest); repeatable, shown in order")
    ap.add_argument("--out", default=DEFAULT_OUT, type=Path,
                    help=f"output directory (default: {DEFAULT_OUT})")
    ap.add_argument("--max-images", type=int, default=MAX_IMAGES,
                    help=f"max entries shown per stage (default {MAX_IMAGES})")
    ap.add_argument("--max-embed-mib", type=int, default=MAX_EMBED_BYTES >> 20,
                    help="per-image embed cap in MiB "
                         f"(default {MAX_EMBED_BYTES >> 20})")
    ap.add_argument("--root", default=".", type=Path,
                    help="root the artifact paths resolve against "
                         "(default: cwd)")
    ap.add_argument("--label", action="append", default=[], metavar="PATH=TEXT",
                    help="override the caption for one artifact path")
    a = ap.parse_args(argv)

    stages_arg: list[tuple[str, Path]] = []
    for item in a.stage:
        # LABEL=PATH: paths never contain '=' but labels may, so split
        # on the LAST '=' (a malformed argument still has no '=' at all).
        lbl, sep, path = item.rpartition("=")
        if not sep or not lbl.strip() or not path.strip():
            print("fleet_progress_gallery: --stage must be LABEL=PATH "
                  f"(got {item!r})", file=sys.stderr)
            return 2
        stages_arg.append((lbl.strip(), Path(path.strip())))
    if stages_arg:
        single = None
        multi = True
    else:
        single = a.evidence if a.evidence is not None else Path(DEFAULT_EVIDENCE)
        multi = False

    root = a.root.resolve()
    out_dir = a.out if a.out.is_absolute() else root / a.out

    if single is not None:
        evidence_path = single if single.is_absolute() else root / single
        stage_defs = [("", evidence_path)]
    else:
        stage_defs = [(lbl, p if p.is_absolute() else root / p)
                      for lbl, p in stages_arg]

    # Guard: never write into (or over) any captured run's own tree.
    out_res = out_dir.resolve()
    for _, ev_path in stage_defs:
        ev_res = ev_path.resolve()
        nested = ev_res == out_res
        for inner, outer in ((ev_res, out_res), (out_res, ev_res)):
            try:
                inner.relative_to(outer)
                nested = True
            except ValueError:
                pass
        if nested:
            print(f"fleet_progress_gallery: refusing --out {out_dir}: output "
                  "must stay outside the evidence tree", file=sys.stderr)
            return 2

    max_images, max_embed = max(0, a.max_images), max(0, a.max_embed_mib << 20)
    stages = [load_stage(lbl, p, root, max_images, max_embed)
              for lbl, p in stage_defs]
    loaded = [st for st in stages
              if st["entries"]
              or (st["kind"] == "run-record" and st["attempts"])]
    if not loaded:
        first_problem = next((st["problem"] for st in stages
                              if st["problem"]), "no usable evidence")
        print(f"fleet_progress_gallery: {first_problem}; nothing written "
              "(no image is ever synthesized)", file=sys.stderr)
        return 2

    labels = {}
    for item in a.label:
        path, sep, text = item.partition("=")
        if sep and path and text:
            labels[path] = text
    for st in stages:
        for ent in st["entries"]:
            ent["caption"] = labels.get(ent["path"], ent["caption"])

    if multi:
        title = ("Progress images — labelled stages from frozen runs "
                 "(real captured frames; statuses restated verbatim)")
    else:
        only = stages[0]
        title = (f"Progress images — captured run "
                 f"{only['run_label']} (frozen evidence)")

    model = {
        "title": title,
        "generated_utc": fmt_utc(time.time()),
        "multi": multi,
        "stages": stages,
    }
    if not multi:
        only = stages[0]
        model.update({
            "run_label": only["run_label"],
            "evidence_path": only["evidence_path"],
            "evidence_sha256": only["evidence_sha256"],
            "evidence": only["facts"] or {},
            "total_png": only["total"],
            "entries": only["entries"],
        })

    try:
        out_dir.mkdir(parents=True, exist_ok=True)
        (out_dir / "index.json").write_text(
            json.dumps(index_model(model), indent=1) + "\n",
            encoding="utf-8")
        (out_dir / "index.html").write_text(render_html(model),
                                            encoding="utf-8")
    except OSError as e:
        print(f"fleet_progress_gallery: cannot write output: {e}",
              file=sys.stderr)
        return 2

    for st in stages:
        print(f"stage: {st['label'] or st['run_label']}")
        print(f"  evidence: {st['evidence_path']}")
        print(f"  evidence sha256: {st['evidence_sha256'] or 'unreadable'}")
        if st["problem"]:
            print(f"  problem: {st['problem']}")
        facts = st["facts"]
        if st["kind"] == "run-record":
            print(f"  attempts: {len(st['attempts'])} restated verbatim "
                  "(no images in a run record)")
            for att in st["attempts"]:
                print(f"    {att['run']}: rc={att['rc']} blocker="
                      f"{att['blocker_line'] or 'none recorded'} input="
                      f"{att['input'] or 'n/a'}")
            limits = st.get("limits") or {}
            for ln in limits.get("limits") or []:
                print(f"  LIMIT (verbatim): {ln}")
            if limits.get("note"):
                print(f"  verification log: {limits['note']}")
        elif facts is not None and facts.get("attempt"):
            print(f"  attempt: {facts['attempt']} rc={facts.get('rc')} "
                  f"(restated verbatim from the parent run record; "
                  "no newer boot status claimed)")
            print(f"  first blocker: {facts['blocker_line'] or 'none recorded'}")
            rep = facts.get("report") or {}
            if rep.get("status"):
                print(f"  sealed runner report status: {rep['status']}")
        elif facts is not None and facts.get("run_log"):
            rl = facts
            have = [name for name, key in
                    (("verification log", "verify_log"),
                     ("visual review", "review"),
                     ("sealed artifact manifest", "seal")) if rl.get(key)]
            print("  run facts: owning run's own "
                  + (", ".join(have) or "nothing (facts via parent "
                     "verification log below)")
                  + " (restated verbatim; no evidence.json in the run "
                    "directory, none invented)")
            for ln in rl.get("pass_lines") or []:
                print(f"  PASS (verbatim): {ln}")
            for ln in rl.get("limits") or []:
                print(f"  LIMIT (verbatim): {ln}")
            review = rl.get("review") or {}
            if review.get("acceptance"):
                print(f"  visual review acceptance (verbatim): "
                      f"{review['acceptance']}")
            cr = rl.get("combat") or {}
            if cr:
                seal = (", covered by the run's own artifact seal"
                        if cr.get("seal_covered") else "")
                print(f"  combat record: {cr.get('path')} "
                      f"sha256={cr.get('sha256')}{seal}")
                print(f"  combat classification (verbatim): "
                      f"{cr.get('classification')}")
                pct = cr.get("normalized_health_percent")
                if pct:
                    print(f"  combat normalized health percent "
                          f"(verbatim): {pct}")
                print(f"  combat persisted experience: "
                      f"{cr.get('experience_before')} -> "
                      f"{cr.get('experience_after')}")
                for s in cr.get("limitations") or []:
                    print(f"  combat limitation (verbatim): {s}")
            ortx = rl.get("own_review") or {}
            if ortx:
                print(f"  run's own plain-text visual review (verbatim, "
                      f"stage-level): {ortx.get('path')} "
                      f"sha256={ortx.get('sha256')}")
            pl = rl.get("parent_log") or {}
            if pl:
                rows = pl.get("state_rows") or []
                print(f"  parent verification log: "
                      f"{len(pl.get('lines') or [])} lines naming this "
                      f"run, restated verbatim ({len(rows)} STATE rows)")
                for ln in pl.get("lines") or []:
                    if ln.startswith("PASS"):
                        print(f"  PASS (parent log, verbatim): {ln}")
            pr = rl.get("parent_review") or {}
            if pr:
                print(f"  parent shared visual review (verbatim, "
                      f"stage-level): {pr.get('path')} "
                      f"sha256={pr.get('sha256')}")
        elif facts is not None:
            print(f"  status: {facts['status']} (restated verbatim; "
                  "no newer boot status claimed)")
            print(f"  first blocker: {facts['blocker_line'] or 'none recorded'}")
            print(f"  stats: "
                  + (", ".join(f"{k} {v}" for k, v in facts["stats"].items())
                     or "n/a"))
        print(f"  images: {len(st['entries'])} shown of {st['total']} "
              f"recorded (bound {a.max_images})")
        for ent in st["entries"]:
            note = "" if ent["state"] == "match" else f"  <-- {ent['state']}"
            print(f"  {ent['state']:>14}: {ent['path']}{note}")
    print(f"wrote: {out_dir / 'index.html'}")
    print(f"wrote: {out_dir / 'index.json'}")
    problems = [ent for st in stages for ent in st["entries"]
                if ent["state"] != "match"]
    problems += [st for st in stages if st["problem"]]
    return 1 if problems else 0


if __name__ == "__main__":
    raise SystemExit(main())
