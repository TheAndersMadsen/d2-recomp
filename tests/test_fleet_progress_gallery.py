#!/usr/bin/env python3
"""Self-test for fleet_progress_gallery.py — authored synthetic evidence
trees in unique per-run temporary directories, plus the real frozen
w17-world evidence, the real published w22-world-unit gfx screenshots
manifest, the real sealed w24-world-play run-3fneosm3 evidence, the
real sealed w32-bridge-exit successful exit-route-f1rfnj5v run, the
real sealed w36-combat-reload / w38-gameplay-loop run-3 reload runs
and the real sealed w41-targeted-gameplay run-3-h8x8pmez combat run,
all exercised strictly read-only.

Checks the contract that matters for honesty and safety:

  * real captured images only: entries are classified against the
    sha256 recorded in the evidence/manifest (manifest entries also
    against their frozen source capture) and a PNG signature/IHDR
    check, and each image is labelled captured (evidence) vs current
    (tree);
  * missing/drifted/not-png/stale-source images are reported, never
    replaced by a placeholder or generated mockup;
  * stages are labelled; each stage's world-frame status is derived
    from its own evidence (none claimed from a bare manifest), status
    and blocker are restated verbatim, a recorded world frame is never
    worded as gameplay-complete, and rain-style visual differences are
    explicitly not movement proof;
  * run-record stages (w24 style) embed no images: per-attempt records,
    sealed runner reports and the run's own LIMIT lines are restated
    verbatim -- failed replays and strict=false guest-exit stay
    visible, never summarized away;
  * the attempt-facts and visual-review adapters attach stage-specific
    facts only where hashes and exact paths match (observations are
    never shown for an image they do not cover, and never across
    same-named files from different attempts);
  * the run-log facts adapter (w26/w29 layout: no evidence.json at all)
    restates the owning run's own verification log, string-observation
    visual review and sealed artifact manifest verbatim, attaches
    review file names only to verified captures, and annotates -- never
    upgrades -- the older recorded full-state-replay failure;
  * the parent-log supplement (bridge-exit layout: the run publishes
    only its own sealed artifact manifest) restates the shared parent
    verification log lines that name the run exactly -- sibling-route
    lines and unnamed summary lines are excluded -- binds well-shaped
    STATE rows to the matching verified captures only, and restates the
    shared plain-text parent visual review at stage level only;
  * the combat-record adapter (w33-combat-observation layout: the run
    publishes its own validated combat-result.json) restates that
    record verbatim (classification, one target identity, raw client
    health, normalized percentages, persisted experience, limitation
    strings), seal-validates it against the run's own artifact seal,
    binds per-label observations to verified captures only, restates
    the run's own plain-text visual review at stage level, and never
    attaches parent-log lines that name no run -- one recorded
    deliberate attack, never general combat acceptance; the record
    itself claims no second-session reload, and where the gallery also
    stages a later boot owner's distinct verified reload run, that
    stage's own recorded scope applies and this record's own
    limitations stay unchanged;
  * the wave-40 reload stages reuse the existing run-log adapter with
    no new schema: the sealed w36-combat-reload run restates its own
    sealed artifact manifest and its own plain-text visual review (its
    parent log names no run exactly, so nothing is attached from it),
    and the sealed w38-gameplay-loop run-3 restates only the
    parent-log lines that name it exactly (its "run3 ..." lines name
    no run and stay excluded); both stages are read-only over real
    captures and never infer health or experience from pixels -- the
    owner's saved bitstream HP 12921/14080 and the live
    client-observed HP 12800/14080 stay distinct owner-recorded values
    from different sources, and no second kill is claimed;
  * the tool is read-only over its inputs (tree snapshot before/after)
    and never writes inside any evidence tree;
  * output is bounded (--max-images, --max-embed-mib).

Run: python3 tests/test_fleet_progress_gallery.py
"""

from __future__ import annotations

import base64
import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(
    (p for p in [HERE, *HERE.parents]
     if (p / "tools" / "fleet_progress_gallery.py").is_file()),
    None,
)
if ROOT is None:  # keep the failure local and obvious
    raise SystemExit(
        "test_fleet_progress_gallery: cannot locate tools/"
        "fleet_progress_gallery.py above %s" % HERE)
TOOL = ROOT / "tools" / "fleet_progress_gallery.py"

W17_EVIDENCE = ROOT / "build" / "w17-world" / "evidence.json"
W17_MENU_SHA = "b7cd27e52168f25567578e6904a97730c8aa7479ff91d32b2f74c3ebcfc15891"
W17_FORM_SHA = ("6c58a5096fd3a3d670f8fdaf060caf1b1f3f283a9858f43ed770d1c47854"
                "6458")

MARKER = b"\xde\xad\xbe\xef"  # must never end up inside a generated PNG

W22_MANIFEST = (ROOT / "build" / "w22-world-unit" / "gfx" /
                "run-8y84fweh" / "screenshots.json")
W22_FINAL_SHA = ("ffdc2bcf22930ef78233d55e3ef4ca2ef71142aac324bcf158f19148"
                 "2ffe34e2")
W22_FINAL_SOURCE_SHA = ("d1ee667556ef927cb090c710a0ee2263be0d3884fa9040f65"
                        "cc778f7446d1c74")

W24_RUN = ROOT / "build" / "w24-world-play" / "run-3fneosm3"
W24_RUN_RECORD = W24_RUN / "evidence.json"
W24_ATTEMPT2_MANIFEST = W24_RUN / "attempt2-png" / "manifest.json"
W24_ATTEMPT6_MANIFEST = W24_RUN / "attempt6-png" / "manifest.json"

W26_RUN1 = ROOT / "build" / "w26-registry-reload" / "run-kwkc5589"
W26_RUN2 = ROOT / "build" / "w26-registry-reload" / "final-1zx9tpki"
W26_F1_MANIFEST = W26_RUN1 / "fullstate1-png" / "manifest.json"
W26_F2_MANIFEST = W26_RUN2 / "fullstate2-png" / "manifest.json"
W29_RUN = ROOT / "build" / "w29-world-gameplay" / "run-myj1gums"
W29_PANELS_MANIFEST = W29_RUN / "panels-png" / "manifest.json"

W32_BRIDGE_RUN = ROOT / "build" / "w32-bridge-exit" / "exit-route-f1rfnj5v"
W32_BRIDGE_MANIFEST = W32_BRIDGE_RUN / "exit-png" / "manifest.json"

W33_COMBAT_RUN = (ROOT / "build" / "w33-combat-observation"
                  / "observe-0xvelqfy")
W33_COMBAT_MANIFEST = W33_COMBAT_RUN / "observe-png" / "manifest.json"

W36_RELOAD_RUN = (ROOT / "build" / "w36-combat-reload"
                  / "reload-sh4st9x9")
W36_RELOAD_MANIFEST = W36_RELOAD_RUN / "observe-png" / "manifest.json"

W38_RUN3_RUN = ROOT / "build" / "w38-gameplay-loop" / "run-3-jogq0ejb"
W38_RUN3_MANIFEST = W38_RUN3_RUN / "observe-png" / "manifest.json"


def make_png(width=1, height=1, pixel=b"\x10\x20\x30"):
    """Minimal authored RGB PNG (no game bytes, no external assets)."""
    def chunk(typ, data):
        return (struct.pack(">I", len(data)) + typ + data
                + struct.pack(">I", zlib.crc32(typ + data) & 0xFFFFFFFF))
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    raw = b"".join(b"\x00" + pixel * width for _ in range(height))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr)
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


class Fixture:
    """Synthetic evidence tree in a unique temporary directory."""

    def __init__(self, name: str):
        self._tmp = tempfile.TemporaryDirectory(
            prefix=f"progress_gallery_{name}_")
        self.base = Path(self._tmp.name) / "tree"
        self.build = self.base / "build" / "w17-world"
        self.build.mkdir(parents=True)
        self.out = Path(self._tmp.name) / "out"

    def cleanup(self):
        self._tmp.cleanup()

    def add_png(self, rel="build/w17-world/menu.png", body=None):
        p = self.base / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(body if body is not None else make_png())
        return p

    def write_evidence(self, artifacts, **extra) -> Path:
        ev = {"status": "blocked",
              "blocker": {"line": "kind=cpu-trap pc=00464d65",
                          "kind": "cpu-trap", "pc": "00464d65",
                          "import": None},
              "loader": "134424507 LoadLibraryExA s0=\"D2.LNG\"",
              "stats": {"import_calls": "1", "unresolved": "1"},
              "input": "INPUT-STATS steps=2 executed=1",
              "initial_saves": [{"path": "sandbox/FleetHero.d2s",
                                 "sha256": "aa", "length": 335,
                                 "checksum": "8952c571"}],
              "canonical_library_sha256": "ca" * 32,
              "final_frame_bytes": 0,
              "artifacts": artifacts}
        ev.update(extra)
        p = self.build / "evidence.json"
        p.write_text(json.dumps(ev, indent=1), encoding="utf-8")
        return p

    def default_tree(self):
        menu = self.add_png("build/w17-world/menu.png")
        form = self.add_png("build/w17-world/creation-form.png",
                            make_png(pixel=b"\x30\x40\x50"))
        ev = self.write_evidence({
            "build/w17-world/menu.png": sha(menu.read_bytes()),
            "build/w17-world/creation-form.png": sha(form.read_bytes()),
        })
        return ev

    def add_manifest_stage(self,
                           run="build/w22-world-unit/gfx/run-test1234",
                           sibling=True):
        """A synthetic w22-style screenshots-manifest run: authored tiny
        frozen PPM sources, PNG conversions, screenshots.json, and an
        optional sibling evidence.json with a timeout blocker."""
        base = self.base / run
        frozen = base / "frozen" / "build" / "create-world"
        (frozen / "entry.shots").mkdir(parents=True)
        ppms = {
            "entry.frame.ppm": b"\x11" * 64,
            "entry.shots/04-after-create.ppm": b"\x22" * 64,
            "entry.shots/05-world-or-blocker.ppm": b"\x33" * 64,
        }
        for rel, body in ppms.items():
            (frozen / rel).write_bytes(body)
        pairs = [
            ("final-frame.png", "entry.frame.ppm", b"\x10\x20\x30"),
            ("after-create.png", "entry.shots/04-after-create.ppm",
             b"\x40\x50\x60"),
            ("last-scripted-shot.png", "entry.shots/05-world-or-blocker.ppm",
             b"\x70\x80\x90"),
        ]
        entries = []
        for png_name, ppm_rel, pixel in pairs:
            png_path = base / png_name
            png_path.write_bytes(make_png(2, 2, pixel))
            ppm_path = frozen / ppm_rel
            entries.append({
                "source": str(ppm_path.relative_to(self.base)),
                "source_sha256": sha(ppm_path.read_bytes()),
                "png": str(png_path.relative_to(self.base)),
                "png_sha256": sha(png_path.read_bytes()),
                "pixel_exact": True,
            })
        manifest = base / "screenshots.json"
        manifest.write_text(json.dumps(entries, indent=1), encoding="utf-8")
        if sibling:
            report = frozen / "report.json"
            report.write_text('{"status": "blocked"}\n', encoding="utf-8")
            ev = {
                "complete": False,
                "status": "blocked",
                "blocker": {"line": "kind=timeout seconds=65",
                            "kind": "timeout", "pc": None, "import": None},
                "stats": {"import_calls": "100", "shim_calls": "98",
                          "unresolved": "0"},
                "input": "INPUT-STATS steps=3 executed=3",
                "loader": "1 LoadLibraryExA s0=\"D2.LNG\"",
                "final_frame_bytes": 64,
                "world_frame_observed": True,
                "visual_review": ("Authored synthetic review text: camp, "
                                  "NPCs, rain, HUD."),
                "screenshots_manifest_sha256": sha(manifest.read_bytes()),
                "library_sha256": "ab" * 32,
            }
            ev["artifacts"] = {
                str(report.relative_to(self.base)): sha(report.read_bytes())}
            (base / "evidence.json").write_text(
                json.dumps(ev, indent=1), encoding="utf-8")
        return manifest

    def add_w24_style_run(self, run="build/run-rec/run-abc1234",
                          verify_log=True, reports=True):
        """A synthetic w24-style run-record tree: run-record
        evidence.json (attempt1 rc=2 failed with no guest input,
        attempt2 rc=4 timeout with a state row and a save, attempt3 rc=0
        guest-exit), optional verify-final.log with LIMIT lines and
        per-attempt sealed runner reports. Returns (run dir, attempts)."""
        base = self.base / run
        (base / "frozen" / "build").mkdir(parents=True)
        attempts = [
            {"run": "attempt1", "rc": 2, "blocker": None, "stats": {},
             "input": "no guest input executed", "world": [], "saves": []},
            {"run": "attempt2", "rc": 4,
             "blocker": {"line": "kind=timeout seconds=95",
                         "kind": "timeout", "pc": None, "import": None},
             "stats": {"import_calls": "10", "unresolved": "0"},
             "input": "INPUT-STATS steps=3 executed=3",
             "world": [{"label": "after-move", "x_tile": "100",
                        "y_tile": "200", "mode": "5", "presents": "900"}],
             "saves": [{"path": "sandbox/attempt2/Hero.d2s", "size": 980,
                        "checksum": "aaaa1111", "name": "Hero",
                        "class": 4, "level": 1}]},
            {"run": "attempt3", "rc": 0, "blocker": None,
             "stats": {"import_calls": "11", "unresolved": "0"},
             "input": "INPUT-STATS steps=4 executed=4",
             "world": [{"label": "reloaded-movement", "x_tile": "300",
                        "y_tile": "400", "mode": "5", "presents": "950"}],
             "saves": []},
        ]
        ev = base / "evidence.json"
        ev.write_text(json.dumps(attempts, indent=1), encoding="utf-8")
        if verify_log:
            (base / "verify-final.log").write_text(
                "PASS synthetic pass line\n"
                "LIMIT full registry replay failed before guest execution\n"
                "LIMIT runner strict remains false: status guest-exit\n",
                encoding="utf-8")
        if reports:
            for att, status in (("attempt1", "setup-failed"),
                                ("attempt2", "blocked"),
                                ("attempt3", "guest-exit")):
                rp = base / "frozen" / "build" / att / "report.json"
                rp.parent.mkdir(parents=True, exist_ok=True)
                rp.write_text(json.dumps(
                    {"status": status,
                     "scope": "authored synthetic scope; not gameplay"},
                    indent=1), encoding="utf-8")
        return base, attempts

    def add_attempt_manifest(self, run, attempt, pixel, shot_names):
        """PNGs + frozen PPM sources + a w22-style manifest.json in
        <run>/<attempt>-png/, mirroring the w24 per-attempt layout."""
        base = self.base / run
        frozen = base / "frozen" / "build" / attempt
        shots = frozen / "entry.shots"
        shots.mkdir(parents=True, exist_ok=True)
        entries = []
        for i, name in enumerate(shot_names):
            ppm = shots / f"{name}.ppm"
            ppm.write_bytes(bytes([i + 1]) * 64)
            png = base / f"{attempt}-png" / f"{i:02d}-{name}.png"
            png.parent.mkdir(parents=True, exist_ok=True)
            png.write_bytes(make_png(2, 2, bytes([i + 1, pixel, pixel])))
            entries.append({
                "source": str(ppm.relative_to(self.base)),
                "source_sha256": sha(ppm.read_bytes()),
                "png": str(png.relative_to(self.base)),
                "png_sha256": sha(png.read_bytes()),
                "pixel_exact": True})
        mpath = base / f"{attempt}-png" / "manifest.json"
        mpath.write_text(json.dumps(entries, indent=1), encoding="utf-8")
        return mpath

    def add_run_log_run(self, run="build/run-log/run-xyz1234",
                        review_style="observations"):
        """A synthetic w26/w29-style run tree: a screenshots manifest
        in <run>/shots-png/ and no evidence.json anywhere; the run
        publishes its own verify-final.log (PASS+LIMIT lines), a
        string-observation visual-review.json ("observations" style,
        or the single-string "observed" style) and its own sealed
        artifact manifest.json. Returns the shots-png manifest path."""
        base = self.base / run
        frozen = base / "frozen" / "build" / "cycle" / "entry.shots"
        frozen.mkdir(parents=True)
        entries = []
        for i, name in enumerate(("00-reload-main-menu", "01-shot-named")):
            ppm = frozen / f"{name}.ppm"
            ppm.write_bytes(bytes([i + 1]) * 64)
            png = base / "shots-png" / f"{name}.png"
            png.parent.mkdir(parents=True, exist_ok=True)
            png.write_bytes(make_png(2, 2, bytes([i + 1, 0x50, 0x60])))
            entries.append({
                "source": str(ppm.relative_to(self.base)),
                "source_sha256": sha(ppm.read_bytes()),
                "png": str(png.relative_to(self.base)),
                "png_sha256": sha(png.read_bytes()),
                "pixel_exact": True})
        mpath = base / "shots-png" / "manifest.json"
        mpath.write_text(json.dumps(entries, indent=1), encoding="utf-8")
        (base / "verify-final.log").write_text(
            "PASS synthetic registry-exact full-state reload cycle\n"
            "PASS synthetic guest ExitProcess(0), rc0; strict remains "
            "false: status guest-exit\n"
            "LIMIT synthetic legacy restoration is explicit; not "
            "automatic\n",
            encoding="utf-8")
        review = {"reviewed": ["01-shot-named.png"]}
        if review_style == "observations":
            review["observations"] = [
                "Authored synthetic observation: reloaded camp visible."]
            review["not_claimed"] = ["combat"]
            review["acceptance"] = "authored synthetic acceptance line"
        else:
            review["observed"] = ("Authored synthetic single observed "
                                  "string.")
        (base / "visual-review.json").write_text(
            json.dumps(review, indent=1), encoding="utf-8")
        seal = [{"path": "build/game/libgame114b.a",
                 "sha256": "cd" * 32},
                {"path": "build/game/other.o", "sha256": "bb" * 32}]
        (base / "manifest.json").write_text(
            json.dumps(seal, indent=1), encoding="utf-8")
        return mpath

    def add_bridge_exit_run(self,
                            run="build/bridge-exit/exit-route-t1234567",
                            own_log=False, drift=None):
        """A synthetic w32-bridge-exit-style run: a screenshots manifest
        in <run>/exit-png/, the run's own sealed artifact manifest.json,
        and (unless own_log) NO verify-final.log or visual-review.json
        of its own. The parent task directory publishes a shared
        verify-final.log -- lines naming this run, a sibling route, an
        unnamed RESULT line, a run-less LIMIT note, an unnamed summary
        line and a malformed STATE line -- plus a shared plain-text
        visual-review.txt. Returns the manifest path."""
        base = self.base / run
        frozen = base / "frozen" / "build" / "exit" / "entry.shots"
        frozen.mkdir(parents=True)
        entries = []
        for i, name in enumerate(("00-loaded-world", "01-cross-2",
                                  "02-cross-3")):
            ppm = frozen / f"{name}.ppm"
            ppm.write_bytes(bytes([i + 1]) * 64)
            png = base / "exit-png" / f"{name}.png"
            png.parent.mkdir(parents=True, exist_ok=True)
            png.write_bytes(make_png(2, 2, bytes([i + 1, 0x40, 0x50])))
            entries.append({
                "source": str(ppm.relative_to(self.base)),
                "source_sha256": sha(ppm.read_bytes()),
                "png": str(png.relative_to(self.base)),
                "png_sha256": sha(png.read_bytes()),
                "pixel_exact": True})
        if drift is not None:
            (base / "exit-png" / drift).write_bytes(
                make_png(2, 2, b"\xff\x00\x00"))
        mpath = base / "exit-png" / "manifest.json"
        mpath.write_text(json.dumps(entries, indent=1), encoding="utf-8")
        (base / "manifest.json").write_text(
            json.dumps([{"path": "build/game/libgame114b.a",
                         "sha256": "cd" * 32}], indent=1),
            encoding="utf-8")
        if own_log:
            (base / "verify-final.log").write_text(
                "PASS own synthetic run log line\n", encoding="utf-8")
            (base / "visual-review.json").write_text(
                json.dumps({"reviewed": ["01-cross-2.png"],
                            "observations":
                                ["Authored own review observation."]},
                           indent=1), encoding="utf-8")
        name = base.name
        parent = base.parent
        (parent / "verify-final.log").write_text(
            f"PASS {name} exact accepted closure\n"
            f"STATE {name} loaded-world tile 100 200 level 1\n"
            f"STATE {name} cross-2 tile 300 400 level 1\n"
            f"STATE {name} cross-3 tile 500 600 level 2\n"
            f"STATE {name} odd label 9 9\n"
            f"PASS {name} 3 pixel-exact screenshots\n"
            "PASS exit-route-sibling99 exact closure\n"
            "STATE exit-route-sibling99 loaded-world tile 1 2 level 1\n"
            "RESULT independently observed level IDs: ['1', '2']\n"
            "LIMIT shared note without a run token\n"
            "PASS EXACT TRANSITION level1 (300,400) -> level2 (500,600)\n",
            encoding="utf-8")
        (parent / "visual-review.txt").write_text(
            "Authored shared review covering both routes.\n"
            "Run2 frame01-cross-2: authored synthetic observation.\n",
            encoding="utf-8")
        return mpath

    def add_combat_observe_run(self,
                               run="build/combat-obs/observe-t1234567",
                               drift=None, corrupt_record=False):
        """A synthetic w33-combat-observation-style run: a screenshots
        manifest in <run>/observe-png/, the run's own validated combat
        record combat-result.json (one deliberate attack: same target
        identity, raw client health 32768 -> 11776 -> 0, normalized
        percentages, persisted experience 0 -> 33, limitation strings),
        the run's own immutable artifact-seal.json covering the record's
        exact path and sha256, a sealed artifact manifest.json subset
        and the run's own plain-text visual-review.txt. The parent task
        directory publishes a verify-final.log whose lines name NO run
        (the exact-name gate must exclude every line). Returns the
        observe-png manifest path."""
        base = self.base / run
        frozen = base / "frozen" / "build" / "observe" / "entry.shots"
        frozen.mkdir(parents=True)
        names = ("00-loaded-world", "01-target-before", "02-attack-mid",
                 "03-attack-end")
        entries = []
        for i, name in enumerate(names):
            ppm = frozen / f"{name}.ppm"
            ppm.write_bytes(bytes([i + 1]) * 64)
            png = base / "observe-png" / f"{name}.png"
            png.parent.mkdir(parents=True, exist_ok=True)
            png.write_bytes(make_png(2, 2, bytes([i + 1, 0x60, 0x70])))
            entries.append({
                "source": str(ppm.relative_to(self.base)),
                "source_sha256": sha(ppm.read_bytes()),
                "png": str(png.relative_to(self.base)),
                "png_sha256": sha(png.read_bytes()),
                "pixel_exact": True})
        if drift is not None:
            (base / "observe-png" / drift).write_bytes(
                make_png(2, 2, b"\xff\x00\x00"))
        mpath = base / "observe-png" / "manifest.json"
        mpath.write_text(json.dumps(entries, indent=1), encoding="utf-8")
        record = {
            "classification":
                "authored synthetic client-observed attack/damage/kill "
                "with persisted experience corroboration",
            "target": {"unit": "a1b2c3d4", "type": 1, "id": 14,
                       "class": 5, "visible_name": "Zombie",
                       "path": "b2c3d4e5", "statlist": "c3d4e5f6"},
            "observations": [
                {"label": "target-before", "unit": "a1b2c3d4",
                 "mode": "1", "path": "b2c3d4e5", "statlist": "c3d4e5f6",
                 "hp_raw": "32768", "maxhp_raw": "32768",
                 "presents": "2235"},
                {"label": "attack-mid", "unit": "a1b2c3d4",
                 "mode": "3", "path": "b2c3d4e5", "statlist": "c3d4e5f6",
                 "hp_raw": "11776", "maxhp_raw": "32768",
                 "presents": "2253"},
                {"label": "attack-end", "unit": "a1b2c3d4",
                 "mode": "12", "path": "b2c3d4e5", "statlist": "c3d4e5f6",
                 "hp_raw": "0", "maxhp_raw": "32768",
                 "presents": "2288"},
            ],
            "normalized_health_percent": [100, 35.9375, 0],
            "experience_before": 0,
            "experience_after": 33,
            "save_bytes_before": 980,
            "save_bytes_after": 985,
            "limitations": [
                "authored synthetic limitation: no broader combat-system "
                "acceptance",
                "authored synthetic limitation: no second session reload "
                "of the combat save",
            ],
        }
        rp = base / "combat-result.json"
        rp.write_text(json.dumps(record, indent=1), encoding="utf-8")
        if corrupt_record:
            rp.write_text("{not the recorded shape", encoding="utf-8")
        seal = [{"path": str(rp), "sha256": sha(rp.read_bytes())},
                {"path": "build/game/libgame114b.a", "sha256": "cd" * 32}]
        (base / "artifact-seal.json").write_text(
            json.dumps(seal, indent=1), encoding="utf-8")
        (base / "manifest.json").write_text(
            json.dumps([{"path": "build/game/libgame114b.a",
                         "sha256": "cd" * 32}], indent=1),
            encoding="utf-8")
        (base / "visual-review.txt").write_text(
            "Authored synthetic combat review: images alone are not "
            "proof.\n", encoding="utf-8")
        # parent verification log: known markers, but NO line names
        # this run exactly (no run token in second position)
        (base.parent / "verify-final.log").write_text(
            "PASS synthetic combat target same unit/path/stat owner: "
            "health32768 ->0\n"
            "PASS both synthetic runs sealed; no further boot\n"
            "PLAYER target-before level 2 tile 1 2 hp 32768 max 32768\n",
            encoding="utf-8")
        return mpath

    def run(self, *args):
        return subprocess.run(
            [sys.executable, str(TOOL), *args],
            capture_output=True, text=True, cwd=self.base)

    def snapshot(self) -> dict:
        """Every file's identity under the input tree (never the output)."""
        state = {}
        for dirpath, dirnames, filenames in os.walk(self.base):
            d = Path(dirpath)
            state[str(d.relative_to(self.base))] = sorted(dirnames)
            for name in filenames:
                p = d / name
                state[str(p.relative_to(self.base))] = sha(p.read_bytes())
        return state


class HappyPathTest(unittest.TestCase):
    def test_gallery_written_inputs_untouched_selfcontained(self):
        fx = Fixture("happy")
        self.addCleanup(fx.cleanup)
        ev = fx.default_tree()
        before = fx.snapshot()
        r = fx.run("--evidence", "build/w17-world/evidence.json",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        # inputs unchanged
        self.assertEqual(before, fx.snapshot())
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        # both real captured images embedded as data URIs, nothing external
        self.assertEqual(html_text.count("data:image/png;base64,"), 2)
        for rel in ("build/w17-world/menu.png",
                    "build/w17-world/creation-form.png"):
            b64 = base64.b64encode(
                (fx.base / rel).read_bytes()).decode("ascii")
            self.assertIn(b64, html_text)
            self.assertIn(rel, html_text)
        self.assertNotIn("http://", html_text)
        self.assertNotIn("https://", html_text)
        self.assertEqual([e["state"] for e in idx["entries"]],
                         ["match", "match"])
        self.assertEqual(idx["total_png"], 2)
        self.assertEqual(idx["evidence"]["status"], "blocked")
        for ent in idx["entries"]:
            self.assertEqual(ent["recorded_sha256"], ent["current_sha256"])

    def test_evidence_sha_recorded(self):
        fx = Fixture("evsha")
        self.addCleanup(fx.cleanup)
        fx.default_tree()
        fx.run("--out", str(fx.out))
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        self.assertEqual(idx["evidence_sha256"],
                         sha((fx.base / "build/w17-world/evidence.json")
                             .read_bytes()))


class HonestyTest(unittest.TestCase):
    def test_no_world_frame_and_no_newer_status_claim(self):
        fx = Fixture("honesty")
        self.addCleanup(fx.cleanup)
        fx.default_tree()
        fx.run("--out", str(fx.out))
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("No world frame exists", html_text)
        self.assertIn("final framebuffer was 0 bytes", html_text)
        self.assertIn("no generated mockups", html_text)
        self.assertIn("no claim about any newer boot status", html_text)
        self.assertIn("blocked", html_text)
        self.assertIn("kind=cpu-trap pc=00464d65", html_text)

    def test_captured_vs_current_labels(self):
        fx = Fixture("labels")
        self.addCleanup(fx.cleanup)
        fx.default_tree()
        fx.run("--out", str(fx.out))
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("captured (frozen run evidence):", html_text)
        self.assertIn("current (live tree):", html_text)
        self.assertIn("current tree matches evidence", html_text)

    def test_known_captions_and_override(self):
        fx = Fixture("captions")
        self.addCleanup(fx.cleanup)
        fx.default_tree()
        fx.run("--out", str(fx.out), "--label",
               "build/w17-world/menu.png=Authored caption here")
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("Authored caption here", html_text)
        self.assertIn("Captured hero-creation form", html_text)


class FailureClassificationTest(unittest.TestCase):
    def test_missing_image_exit1_marked_not_synthesized(self):
        fx = Fixture("missing")
        self.addCleanup(fx.cleanup)
        ev = fx.default_tree()
        (fx.base / "build/w17-world/menu.png").unlink()
        r = fx.run("--out", str(fx.out))
        self.assertEqual(r.returncode, 1)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        by_path = {e["path"]: e for e in idx["entries"]}
        self.assertEqual(by_path["build/w17-world/menu.png"]["state"],
                         "missing")
        self.assertFalse(by_path["build/w17-world/menu.png"]["present"])
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("MISSING from the current tree", html_text)
        # still only the one real image is embedded
        self.assertEqual(html_text.count("data:image/png;base64,"), 1)
        self.assertEqual(ev.read_text().count("menu.png"), 1)

    def test_drifted_image_exit1(self):
        fx = Fixture("drift")
        self.addCleanup(fx.cleanup)
        fx.default_tree()
        # rewrite as a *different valid* PNG; the recorded hash now drifts
        fx.add_png("build/w17-world/menu.png", make_png(pixel=b"\xff\x00\x00"))
        r = fx.run("--out", str(fx.out))
        self.assertEqual(r.returncode, 1)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        states = {e["path"]: e["state"] for e in idx["entries"]}
        self.assertEqual(states["build/w17-world/menu.png"], "drifted")
        self.assertEqual(states["build/w17-world/creation-form.png"], "match")
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("DRIFTED: current bytes differ from evidence", html_text)

    def test_not_png_exit1_not_embedded(self):
        fx = Fixture("notpng")
        self.addCleanup(fx.cleanup)
        fake = MARKER + b"not a png at all"
        ev = fx.default_tree()
        fx.add_png("build/w17-world/menu.png", fake)
        # keep the recorded hash honest so only the PNG check fails
        evidence = json.loads(ev.read_text(encoding="utf-8"))
        evidence["artifacts"]["build/w17-world/menu.png"] = sha(fake)
        ev.write_text(json.dumps(evidence, indent=1), encoding="utf-8")
        r = fx.run("--out", str(fx.out))
        self.assertEqual(r.returncode, 1)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        states = {e["path"]: e["state"] for e in idx["entries"]}
        self.assertEqual(states["build/w17-world/menu.png"], "not-png")
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("NOT A PNG: signature/IHDR check failed", html_text)
        # its bytes are never embedded; only the one real PNG is
        self.assertNotIn(base64.b64encode(fake).decode("ascii"), html_text)
        self.assertEqual(html_text.count("data:image/png;base64,"), 1)

    def test_too_large_bound_skips_embedding(self):
        fx = Fixture("toolarge")
        self.addCleanup(fx.cleanup)
        fx.default_tree()
        r = fx.run("--out", str(fx.out), "--max-embed-mib", "0")
        self.assertEqual(r.returncode, 1)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        self.assertTrue(all(e["state"] == "too-large" for e in idx["entries"]))
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertNotIn("data:image/png;base64,", html_text)
        self.assertIn("TOO LARGE to embed", html_text)

    def test_max_images_bounds_entries(self):
        fx = Fixture("bound")
        self.addCleanup(fx.cleanup)
        artifacts = {}
        for i in range(3):
            p = fx.add_png(f"build/w17-world/img{i}.png",
                           make_png(pixel=bytes([i, 0, 0])))
            artifacts[f"build/w17-world/img{i}.png"] = sha(p.read_bytes())
        fx.write_evidence(artifacts)
        r = fx.run("--out", str(fx.out), "--max-images", "2")
        self.assertEqual(r.returncode, 0)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        self.assertEqual(len(idx["entries"]), 2)
        self.assertEqual(idx["total_png"], 3)


class NothingWrittenTest(unittest.TestCase):
    def test_missing_evidence_exit2_no_output(self):
        fx = Fixture("noev")
        self.addCleanup(fx.cleanup)
        r = fx.run("--evidence", "build/w17-world/evidence.json",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 2)
        self.assertFalse(fx.out.exists())

    def test_unreadable_evidence_exit2_no_output(self):
        fx = Fixture("badjson")
        self.addCleanup(fx.cleanup)
        (fx.build / "evidence.json").write_text("{not json", encoding="utf-8")
        r = fx.run("--out", str(fx.out))
        self.assertEqual(r.returncode, 2)
        self.assertFalse(fx.out.exists())

    def test_no_png_artifacts_exit2_no_output(self):
        fx = Fixture("nopng")
        self.addCleanup(fx.cleanup)
        log = fx.build / "run.log"
        log.write_text("log line\n", encoding="utf-8")
        fx.write_evidence({"build/w17-world/run.log": sha(log.read_bytes())})
        r = fx.run("--out", str(fx.out))
        self.assertEqual(r.returncode, 2)
        self.assertFalse(fx.out.exists())

    def test_output_inside_evidence_tree_refused(self):
        fx = Fixture("guard")
        self.addCleanup(fx.cleanup)
        before = fx.snapshot()
        for out in ("build/w17-world", "build/w17-world/gallery", "."):
            r = fx.run("--out", out)
            self.assertEqual(r.returncode, 2, out)
        self.assertEqual(before, fx.snapshot())


class ManifestStageTest(unittest.TestCase):
    """w22-style screenshots-manifest stages, synthetic and authored."""

    def test_manifest_happy_path_world_frame_timeout(self):
        fx = Fixture("manifest")
        self.addCleanup(fx.cleanup)
        manifest = fx.add_manifest_stage()
        before = fx.snapshot()
        r = fx.run("--stage", f"first world capture={manifest}",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(before, fx.snapshot())
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        self.assertEqual(len(idx["stages"]), 1)
        entries = idx["stages"][0]["entries"]
        self.assertEqual([e["state"] for e in entries], ["match"] * 3)
        self.assertEqual(html_text.count("data:image/png;base64,"), 3)
        # evidence-driven honesty, restated verbatim
        self.assertIn("A world frame was observed", html_text)
        self.assertIn("kind=timeout seconds=65", html_text)
        self.assertIn("unresolved 0", html_text)
        self.assertIn("not movement proof", html_text)
        self.assertIn("captured (frozen run evidence):", html_text)
        self.assertIn("source (frozen capture):", html_text)
        self.assertIn("pixel_exact=True", html_text)
        st = idx["stages"][0]
        self.assertEqual(st["run_label"], "run-test1234")
        self.assertEqual(st["facts"]["status"], "blocked")
        self.assertTrue(st["facts"]["world_frame_observed"])
        self.assertEqual(st["facts"]["screenshots_manifest_sha256"],
                         sha(manifest.read_bytes()))
        self.assertEqual(st["sibling"]["sha256"],
                         sha((fx.base / "build/w22-world-unit/gfx/"
                              "run-test1234/evidence.json").read_bytes()))
        self.assertNotIn("http://", html_text)
        self.assertNotIn("https://", html_text)

    def test_manifest_missing_png_labelled_not_synthesized(self):
        fx = Fixture("manifest-missing")
        self.addCleanup(fx.cleanup)
        fx.add_manifest_stage()
        (fx.base / "build/w22-world-unit/gfx/run-test1234/final-frame.png"
         ).unlink()
        r = fx.run("--stage", "s=build/w22-world-unit/gfx/run-test1234/"
                              "screenshots.json",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 1)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        states = [e["state"] for e in idx["stages"][0]["entries"]]
        self.assertEqual(states, ["missing", "match", "match"])
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("MISSING from the current tree", html_text)
        self.assertEqual(html_text.count("data:image/png;base64,"), 2)

    def test_manifest_stale_png_drift_exit1(self):
        fx = Fixture("manifest-drift")
        self.addCleanup(fx.cleanup)
        fx.add_manifest_stage()
        fx.add_png("build/w22-world-unit/gfx/run-test1234/final-frame.png",
                   make_png(2, 2, b"\xff\x00\x00"))
        r = fx.run("--stage", "s=build/w22-world-unit/gfx/run-test1234/"
                              "screenshots.json",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 1)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        states = [e["state"] for e in idx["stages"][0]["entries"]]
        self.assertEqual(states, ["drifted", "match", "match"])
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("DRIFTED: current bytes differ from evidence",
                      html_text)
        self.assertEqual(html_text.count("data:image/png;base64,"), 2)

    def test_manifest_stale_source_not_shown(self):
        fx = Fixture("manifest-stalesrc")
        self.addCleanup(fx.cleanup)
        fx.add_manifest_stage()
        # the frozen source PPM drifted: provenance chain broken
        (fx.base / "build/w22-world-unit/gfx/run-test1234/frozen/build/"
         "create-world/entry.frame.ppm").write_bytes(b"\x99" * 64)
        png_bytes = (fx.base / "build/w22-world-unit/gfx/run-test1234/"
                     "final-frame.png").read_bytes()
        r = fx.run("--stage", "s=build/w22-world-unit/gfx/run-test1234/"
                              "screenshots.json",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 1)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        states = [e["state"] for e in idx["stages"][0]["entries"]]
        self.assertEqual(states, ["stale-source", "match", "match"])
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("STALE SOURCE", html_text)
        # the PNG itself is fine but unproven: its bytes are not embedded
        self.assertNotIn(base64.b64encode(png_bytes).decode("ascii"),
                         html_text)
        self.assertEqual(html_text.count("data:image/png;base64,"), 2)

    def test_manifest_missing_source_not_shown(self):
        fx = Fixture("manifest-misssrc")
        self.addCleanup(fx.cleanup)
        fx.add_manifest_stage()
        (fx.base / "build/w22-world-unit/gfx/run-test1234/frozen/build/"
         "create-world/entry.frame.ppm").unlink()
        r = fx.run("--stage", "s=build/w22-world-unit/gfx/run-test1234/"
                              "screenshots.json",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 1)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        states = [e["state"] for e in idx["stages"][0]["entries"]]
        self.assertEqual(states, ["missing-source", "match", "match"])
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("SOURCE UNPROVEN", html_text)
        self.assertEqual(html_text.count("data:image/png;base64,"), 2)

    def test_manifest_without_sibling_makes_no_claims(self):
        fx = Fixture("manifest-nosib")
        self.addCleanup(fx.cleanup)
        fx.add_manifest_stage(sibling=False)
        r = fx.run("--stage", "s=build/w22-world-unit/gfx/run-test1234/"
                              "screenshots.json",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("no sibling evidence.json", html_text)
        self.assertIn("no world-frame or boot-status claim", html_text)
        self.assertNotIn("A world frame was observed", html_text)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        self.assertEqual([e["state"] for e in idx["stages"][0]["entries"]],
                         ["match"] * 3)

    def test_missing_stage_labelled_other_stage_shown(self):
        fx = Fixture("stage-missing")
        self.addCleanup(fx.cleanup)
        fx.add_manifest_stage()
        r = fx.run("--stage", "ghost=build/nowhere/evidence.json",
                   "--stage", "s=build/w22-world-unit/gfx/run-test1234/"
                              "screenshots.json",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 1)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        self.assertEqual(len(idx["stages"]), 2)
        self.assertEqual(idx["stages"][0]["problem"], "missing evidence")
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("Stage not shown: missing evidence", html_text)
        self.assertEqual(html_text.count("data:image/png;base64,"), 3)

    def test_all_stages_missing_exit2_no_output(self):
        fx = Fixture("stage-allmissing")
        self.addCleanup(fx.cleanup)
        r = fx.run("--stage", "a=build/nowhere/a.json",
                   "--stage", "b=build/nowhere/b.json",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 2)
        self.assertFalse(fx.out.exists())

    def test_bad_stage_arg_exit2(self):
        fx = Fixture("stage-badarg")
        self.addCleanup(fx.cleanup)
        r = fx.run("--stage", "no-path-here", "--out", str(fx.out))
        self.assertEqual(r.returncode, 2)
        self.assertFalse(fx.out.exists())


class CombinedStagesTest(unittest.TestCase):
    def test_historical_and_world_stages_combined(self):
        fx = Fixture("stages")
        self.addCleanup(fx.cleanup)
        fx.default_tree()
        fx.add_manifest_stage()
        before = fx.snapshot()
        r = fx.run("--stage",
                   "historical: w17-world menu + creation form"
                   "=build/w17-world/evidence.json",
                   "--stage",
                   "first world capture: w22 gfx run"
                   "=build/w22-world-unit/gfx/run-test1234/screenshots.json",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(before, fx.snapshot())
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        self.assertTrue(idx["multi"])
        self.assertEqual(len(idx["stages"]), 2)
        self.assertEqual([e["state"] for e in idx["stages"][0]["entries"]],
                         ["match", "match"])
        self.assertEqual([e["state"] for e in idx["stages"][1]["entries"]],
                         ["match"] * 3)
        self.assertEqual(html_text.count("data:image/png;base64,"), 5)
        self.assertIn("historical: w17-world menu + creation form", html_text)
        self.assertIn("first world capture: w22 gfx run", html_text)
        # per-stage honest banners, both directions
        self.assertIn("No world frame exists", html_text)
        self.assertIn("A world frame was observed", html_text)
        self.assertIn("kind=cpu-trap pc=00464d65", html_text)
        self.assertIn("kind=timeout seconds=65", html_text)
        self.assertIn("Nothing on this page claims that gameplay is complete",
                      html_text)
        self.assertNotIn("http://", html_text)
        self.assertNotIn("https://", html_text)


@unittest.skipUnless(W17_EVIDENCE.is_file(),
                     "real build/w17-world/evidence.json not present")
class RealW17WorldTest(unittest.TestCase):
    """The real frozen w17-world captures, read-only, in a temp out dir."""

    def test_real_gallery_matches_evidence(self):
        with tempfile.TemporaryDirectory(
                prefix="progress_gallery_real_") as tmp:
            out = Path(tmp) / "out"
            r = subprocess.run(
                [sys.executable, str(TOOL),
                 "--evidence", str(W17_EVIDENCE),
                 "--root", str(ROOT), "--out", str(out)],
                capture_output=True, text=True, cwd=str(ROOT))
            self.assertEqual(r.returncode, 0, r.stderr)
            idx = json.loads((out / "index.json").read_text(
                encoding="utf-8"))
            self.assertEqual(idx["run_label"], "w17-world")
            self.assertEqual(idx["total_png"], 2)
            self.assertEqual(idx["evidence"]["status"], "blocked")
            self.assertEqual(idx["evidence"]["final_frame_bytes"], 0)
            states = {e["path"]: e for e in idx["entries"]}
            menu = states["build/w17-world/menu.png"]
            form = states["build/w17-world/creation-form.png"]
            self.assertEqual(menu["state"], "match")
            self.assertEqual(form["state"], "match")
            self.assertEqual(menu["recorded_sha256"], W17_MENU_SHA)
            self.assertEqual(form["recorded_sha256"], W17_FORM_SHA)
            self.assertEqual((menu["width"], menu["height"]), (800, 600))
            self.assertEqual((form["width"], form["height"]), (800, 600))
            html_text = (out / "index.html").read_text(encoding="utf-8")
            self.assertIn("No world frame exists", html_text)
            # the gallery never duplicates the images into tracked files:
            # everything it wrote lives under the requested temp output
            self.assertEqual(sorted(p.name for p in out.iterdir()),
                             ["index.html", "index.json"])


def w22_input_snapshot() -> dict:
    """Hashes of the published immutable w22 gfx evidence this tool reads."""
    run = ROOT / "build" / "w22-world-unit" / "gfx" / "run-8y84fweh"
    rels = ["evidence.json", "screenshots.json", "final-frame.png",
            "after-create.png", "last-scripted-shot.png",
            "frozen/build/create-world/entry.frame.ppm",
            "frozen/build/create-world/entry.shots/04-after-create.ppm",
            "frozen/build/create-world/entry.shots/05-world-or-blocker.ppm"]
    return {r: sha((run / r).read_bytes()) for r in rels}


@unittest.skipUnless(W22_MANIFEST.is_file(),
                     "real build/w22-world-unit gfx screenshots.json "
                     "not present")
class RealW22ManifestTest(unittest.TestCase):
    """The real published w22 gfx run manifest, read-only, temp out."""

    def test_real_manifest_stage_matches_frozen_hashes(self):
        before = w22_input_snapshot()
        with tempfile.TemporaryDirectory(
                prefix="progress_gallery_w22_") as tmp:
            out = Path(tmp) / "out"
            r = subprocess.run(
                [sys.executable, str(TOOL),
                 "--stage",
                 "first world capture: w22-world-unit gfx run-8y84fweh"
                 "=build/w22-world-unit/gfx/run-8y84fweh/screenshots.json",
                 "--root", str(ROOT), "--out", str(out)],
                capture_output=True, text=True, cwd=str(ROOT))
            self.assertEqual(r.returncode, 0, r.stderr)
            idx = json.loads((out / "index.json").read_text(
                encoding="utf-8"))
            self.assertTrue(idx["multi"])
            self.assertEqual(len(idx["stages"]), 1)
            st = idx["stages"][0]
            self.assertEqual(st["run_label"], "run-8y84fweh")
            self.assertEqual(st["total"], 3)
            by_name = {Path(e["path"]).name: e for e in st["entries"]}
            self.assertEqual(
                sorted(by_name),
                ["after-create.png", "final-frame.png",
                 "last-scripted-shot.png"])
            for ent in st["entries"]:
                self.assertEqual(ent["state"], "match")
                self.assertEqual(ent["source"]["state"], "match")
                self.assertTrue(ent["pixel_exact"])
            final = by_name["final-frame.png"]
            self.assertEqual(final["recorded_sha256"], W22_FINAL_SHA)
            self.assertEqual(final["source"]["recorded_sha256"],
                             W22_FINAL_SOURCE_SHA)
            self.assertEqual((final["width"], final["height"]), (800, 600))
            facts = st["facts"]
            self.assertEqual(facts["status"], "blocked")
            self.assertEqual(facts["blocker_line"], "kind=timeout seconds=65")
            self.assertEqual(facts["stats"]["unresolved"], "0")
            self.assertTrue(facts["world_frame_observed"])
            self.assertEqual(facts["screenshots_manifest_sha256"],
                             sha(W22_MANIFEST.read_bytes()))
            html_text = (out / "index.html").read_text(encoding="utf-8")
            self.assertIn("A world frame was observed", html_text)
            self.assertIn("kind=timeout seconds=65", html_text)
            self.assertIn("unresolved 0", html_text)
            self.assertIn("not movement proof", html_text)
            self.assertIn("gameplay-completeness", html_text)
            self.assertEqual(html_text.count("data:image/png;base64,"), 3)
            self.assertEqual(sorted(p.name for p in out.iterdir()),
                             ["index.html", "index.json"])
        self.assertEqual(before, w22_input_snapshot())


class StageArgParsingTest(unittest.TestCase):
    """--stage LABEL=PATH must split on the last '=' so labels may
    themselves contain '=' (e.g. rc=4); paths never do."""

    def test_label_containing_equals_sign_parses(self):
        fx = Fixture("stage-eq")
        self.addCleanup(fx.cleanup)
        manifest = fx.add_manifest_stage()
        r = fx.run("--stage",
                   "attempt2 (rc=4 timeout)="
                   "build/w22-world-unit/gfx/run-test1234/screenshots.json",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        self.assertEqual(idx["stages"][0]["label"],
                         "attempt2 (rc=4 timeout)")
        self.assertEqual([e["state"] for e in idx["stages"][0]["entries"]],
                         ["match"] * 3)

    def test_stage_without_path_still_exit2(self):
        fx = Fixture("stage-eq-bad")
        self.addCleanup(fx.cleanup)
        for arg in ("a=", "no-path-here"):
            r = fx.run("--stage", arg, "--out", str(fx.out))
            self.assertEqual(r.returncode, 2, arg)
        self.assertFalse(fx.out.exists())


class RunRecordStageTest(unittest.TestCase):
    """w24-style run-record stages: facts only, failures kept visible."""

    def test_run_record_facts_only_with_limits_and_reports(self):
        fx = Fixture("runrecord")
        self.addCleanup(fx.cleanup)
        run_dir, _ = fx.add_w24_style_run()
        before = fx.snapshot()
        rel = str(run_dir.relative_to(fx.base) / "evidence.json")
        r = fx.run("--stage", f"sealed run record={rel}",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(before, fx.snapshot())
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        self.assertNotIn("data:image/png;base64,", html_text)
        st = idx["stages"][0]
        self.assertEqual(st["kind"], "run-record")
        self.assertEqual([a["run"] for a in st["attempts"]],
                         ["attempt1", "attempt2", "attempt3"])
        # failures restated verbatim, never hidden
        self.assertIn("no guest input executed", html_text)
        self.assertIn("attempt1", html_text)
        # LIMIT lines restated verbatim
        self.assertIn("LIMIT full registry replay failed before guest "
                      "execution", html_text)
        self.assertIn("LIMIT runner strict remains false: status "
                      "guest-exit", html_text)
        # sealed runner reports restated verbatim
        self.assertIn("setup-failed", html_text)
        self.assertIn("guest-exit", html_text)
        self.assertIn("authored synthetic scope; not gameplay", html_text)
        # index.json carries the same facts without image bytes
        self.assertEqual(st["total"], 0)
        self.assertEqual(st["limits"]["limits"],
                         ["LIMIT full registry replay failed before guest "
                          "execution",
                          "LIMIT runner strict remains false: status "
                          "guest-exit"])
        self.assertEqual(st["reports"]["attempt3"]["status"], "guest-exit")

    def test_run_record_without_verify_log_labelled(self):
        fx = Fixture("runrecord-nolog")
        self.addCleanup(fx.cleanup)
        run_dir, _ = fx.add_w24_style_run(verify_log=False)
        rel = str(run_dir.relative_to(fx.base) / "evidence.json")
        r = fx.run("--stage", f"s={rel}", "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("no verify-final.log next to this run record",
                      html_text)

    def test_malformed_run_record_exit2_nothing_written(self):
        fx = Fixture("runrecord-bad")
        self.addCleanup(fx.cleanup)
        p = fx.build / "evidence.json"
        p.write_text(json.dumps([{"rc": 4}, {"run": "attempt2"}]),
                     encoding="utf-8")
        r = fx.run("--out", str(fx.out))
        self.assertEqual(r.returncode, 2)
        self.assertFalse(fx.out.exists())


class AttemptFactsAdapterTest(unittest.TestCase):
    """The attempt-facts + visual-review adapters over a synthetic
    w24-style run tree: stage-specific facts attach only where hashes
    and exact paths match."""

    def setup_run(self, fx: Fixture):
        run_dir, _ = fx.add_w24_style_run()
        rel_run = str(run_dir.relative_to(fx.base))
        m2 = fx.add_attempt_manifest(rel_run, "attempt2", 0x40,
                                     ["after-create", "after-move"])
        # same-named shot in another attempt, different bytes
        m3 = fx.add_attempt_manifest(rel_run, "attempt3", 0x80,
                                     ["after-move"])
        moved = (fx.base / rel_run / "attempt2-png" / "01-after-move.png")
        review = {"method": "authored synthetic review; no image generation",
                  "observations": [
                      {"path": str(moved.relative_to(fx.base)),
                       "sha256": sha(moved.read_bytes()),
                       "manual_visual_observation":
                           "Authored synthetic observation: terrain shift "
                           "after movement."}]}
        (fx.base / rel_run / "visual-review.json").write_text(
            json.dumps(review, indent=1), encoding="utf-8")
        return m2, m3

    def test_attempt_facts_observation_and_state_row(self):
        fx = Fixture("adapter")
        self.addCleanup(fx.cleanup)
        m2, _ = self.setup_run(fx)
        before = fx.snapshot()
        rel = str(m2.relative_to(fx.base))
        r = fx.run("--stage", f"attempt2 images={rel}",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(before, fx.snapshot())
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        st = idx["stages"][0]
        self.assertEqual(st["kind"], "manifest")
        self.assertEqual(st["facts"]["attempt"], "attempt2")
        self.assertEqual(st["facts"]["rc"], 4)
        self.assertEqual(st["facts"]["blocker_line"],
                         "kind=timeout seconds=95")
        by_name = {Path(e["path"]).name: e for e in st["entries"]}
        self.assertEqual([e["state"] for e in st["entries"]],
                         ["match", "match"])
        moved = by_name["01-after-move.png"]
        created = by_name["00-after-create.png"]
        # state row attached by exact label equality, verbatim
        self.assertEqual(moved["world_row"]["label"], "after-move")
        self.assertEqual(moved["world_row"]["x_tile"], "100")
        self.assertIsNone(created.get("world_row"))
        # observation attached to exactly the covered image
        self.assertEqual(moved["visual_observation"]["text"],
                         "Authored synthetic observation: terrain shift "
                         "after movement.")
        self.assertIsNone(created.get("visual_observation"))
        self.assertIn("Authored synthetic observation: terrain shift "
                      "after movement.", html_text)
        self.assertIn("attempt record (attempt2, rc=4", html_text)
        self.assertIn("not movement proof", html_text)
        # attempt banner names the observed exit semantics only as
        # recorded; no strict-pass upgrade anywhere
        self.assertNotIn("strict pass achieved", html_text)

    def test_observation_not_cross_attached_between_attempts(self):
        fx = Fixture("adapter-cross")
        self.addCleanup(fx.cleanup)
        _, m3 = self.setup_run(fx)
        rel = str(m3.relative_to(fx.base))
        r = fx.run("--stage", f"attempt3 images={rel}",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        st = idx["stages"][0]
        self.assertEqual([e["state"] for e in st["entries"]], ["match"])
        ent = st["entries"][0]
        self.assertIsNone(ent.get("visual_observation"))
        self.assertIsNone(ent.get("world_row"))
        self.assertEqual(st["facts"]["attempt"], "attempt3")
        self.assertEqual(st["facts"]["rc"], 0)
        # its own record and report still restate verbatim
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("guest-exit", html_text)

    def test_drifted_png_drops_stage_specific_facts(self):
        fx = Fixture("adapter-drift")
        self.addCleanup(fx.cleanup)
        m2, _ = self.setup_run(fx)
        target = (fx.base / "build/run-rec/run-abc1234/attempt2-png/"
                          "01-after-move.png")
        target.write_bytes(make_png(2, 2, b"\xff\x00\x00"))
        rel = str(m2.relative_to(fx.base))
        r = fx.run("--stage", f"attempt2 images={rel}",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 1)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        st = idx["stages"][0]
        by_name = {Path(e["path"]).name: e for e in st["entries"]}
        self.assertEqual(by_name["01-after-move.png"]["state"], "drifted")
        self.assertIsNone(by_name["01-after-move.png"]
                          .get("visual_observation"))
        self.assertIsNone(by_name["01-after-move.png"].get("world_row"))
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertNotIn("Authored synthetic observation", html_text)


def w24_input_snapshot() -> dict:
    """Hashes of the sealed immutable w24 evidence this tool reads."""
    rels = ["evidence.json", "verify-final.log", "visual-review.json"]
    rels += [f"frozen/build/attempt{n}/report.json"
             for n in (2, 3, 4, 5, 6)]
    return {r: sha((W24_RUN / r).read_bytes()) for r in rels}


@unittest.skipUnless(W24_RUN_RECORD.is_file(),
                     "real build/w24-world-play/run-3fneosm3 evidence "
                     "not present")
class RealW24RunRecordTest(unittest.TestCase):
    """The real sealed w24 run record, read-only, temp out."""

    def test_real_run_record_restates_attempts_and_limits(self):
        before = w24_input_snapshot()
        with tempfile.TemporaryDirectory(
                prefix="progress_gallery_w24rec_") as tmp:
            out = Path(tmp) / "out"
            r = subprocess.run(
                [sys.executable, str(TOOL),
                 "--stage",
                 "w24 run record (per-attempt facts, no images)"
                 "=build/w24-world-play/run-3fneosm3/evidence.json",
                 "--root", str(ROOT), "--out", str(out)],
                capture_output=True, text=True, cwd=str(ROOT))
            self.assertEqual(r.returncode, 0, r.stderr)
            idx = json.loads((out / "index.json").read_text(
                encoding="utf-8"))
            st = idx["stages"][0]
            self.assertEqual(st["kind"], "run-record")
            self.assertEqual([a["run"] for a in st["attempts"]],
                             ["attempt2", "attempt3", "attempt4",
                              "attempt5", "attempt6"])
            by_run = {a["run"]: a for a in st["attempts"]}
            self.assertEqual(by_run["attempt5"]["rc"], 2)
            self.assertEqual(by_run["attempt5"]["input"],
                             "no guest input executed")
            self.assertEqual(by_run["attempt6"]["rc"], 0)
            self.assertEqual(by_run["attempt6"]["input"],
                             "INPUT-STATS steps=47 executed=44")
            # movement state rows are observer reads, restated verbatim
            a2_rows = {w["label"]: w for w in by_run["attempt2"]["world"]}
            self.assertEqual(a2_rows["before-move"]["x_tile"], "5813")
            self.assertEqual(a2_rows["after-move"]["x_tile"], "5820")
            # LIMIT lines verbatim: failed full replay + strict=false
            self.assertEqual(st["limits"]["limits"],
                             ["LIMIT full registry replay failed before "
                              "guest execution; reload uses saved files "
                              "with fresh registry",
                              "LIMIT runner strict remains false: status "
                              "guest-exit (not a returned entry); no "
                              "aggregate/general-gameplay claim"])
            self.assertEqual(st["reports"]["attempt6"]["status"],
                             "guest-exit")
            html_text = (out / "index.html").read_text(encoding="utf-8")
            self.assertIn("LIMIT full registry replay failed before guest "
                          "execution", html_text)
            self.assertIn("LIMIT runner strict remains false", html_text)
            self.assertIn("no guest input executed", html_text)
            self.assertIn("guest-exit", html_text)
            self.assertNotIn("data:image/png;base64,", html_text)
            self.assertEqual(sorted(p.name for p in out.iterdir()),
                             ["index.html", "index.json"])
        self.assertEqual(before, w24_input_snapshot())


@unittest.skipUnless(W24_ATTEMPT2_MANIFEST.is_file()
                     and W24_ATTEMPT6_MANIFEST.is_file(),
                     "real build/w24-world-play attempt PNG manifests "
                     "not present")
class RealW24ManifestTest(unittest.TestCase):
    """The real sealed w24 attempt manifests through the adapters,
    read-only, temp out."""

    def test_real_attempt_stages_match_and_attach_facts(self):
        before = w24_input_snapshot()
        with tempfile.TemporaryDirectory(
                prefix="progress_gallery_w24man_") as tmp:
            out = Path(tmp) / "out"
            r = subprocess.run(
                [sys.executable, str(TOOL),
                 "--stage",
                 "w24 attempt2: actual movement + Warriv dialogue"
                 "=build/w24-world-play/run-3fneosm3/attempt2-png/"
                 "manifest.json",
                 "--stage",
                 "w24 attempt6: files-only save/reload + second save + "
                 "exit"
                 "=build/w24-world-play/run-3fneosm3/attempt6-png/"
                 "manifest.json",
                 "--root", str(ROOT), "--out", str(out)],
                capture_output=True, text=True, cwd=str(ROOT))
            self.assertEqual(r.returncode, 0, r.stderr)
            idx = json.loads((out / "index.json").read_text(
                encoding="utf-8"))
            self.assertTrue(idx["multi"])
            s2, s6 = idx["stages"]
            self.assertEqual(s2["facts"]["attempt"], "attempt2")
            self.assertEqual(s2["facts"]["rc"], 4)
            self.assertEqual(s2["facts"]["blocker_line"],
                             "kind=timeout seconds=95")
            self.assertEqual(s6["facts"]["attempt"], "attempt6")
            self.assertEqual(s6["facts"]["rc"], 0)
            self.assertEqual(s6["facts"]["report"]["status"], "guest-exit")
            self.assertEqual(len(s2["entries"]), 11)
            self.assertEqual(len(s6["entries"]), 7)
            for st in (s2, s6):
                self.assertTrue(st["entries"])
                for ent in st["entries"]:
                    self.assertEqual(ent["state"], "match")
                    self.assertEqual(ent["source"]["state"], "match")
                    self.assertTrue(ent["pixel_exact"])
            e2 = {Path(e["path"]).name: e for e in s2["entries"]}
            self.assertEqual(e2["07-after-move.png"]["world_row"]["x_tile"],
                             "5820")
            self.assertEqual(
                e2["08-npc-attempt.png"]["visual_observation"]["text"],
                "Actual Warriv greeting dialogue visible above player/NPC.")
            e6 = {Path(e["path"]).name: e for e in s6["entries"]}
            self.assertEqual(e6["02-reloaded-world.png"]["world_row"]
                             ["x_tile"], "4873")
            self.assertEqual(
                e6["03-reloaded-movement.png"]["visual_observation"]["text"],
                "World/camera shift after movement; player tile4881,4228.")
            html_text = (out / "index.html").read_text(encoding="utf-8")
            self.assertIn("Actual Warriv greeting dialogue visible above "
                          "player/NPC.", html_text)
            self.assertIn("guest-exit", html_text)
            self.assertIn("LIMIT full registry replay failed before guest "
                          "execution", html_text)
            self.assertIn("not movement proof", html_text)
            self.assertEqual(html_text.count("data:image/png;base64,"), 18)
            self.assertEqual(sorted(p.name for p in out.iterdir()),
                             ["index.html", "index.json"])
        self.assertEqual(before, w24_input_snapshot())


class RunLogAdapterTest(unittest.TestCase):
    """The run-log facts adapter over a synthetic w26/w29-style run
    tree: the owning run's own files restated verbatim, string-review
    names attached only to verified captures, nothing invented."""

    def test_run_log_facts_restated_and_names_attached(self):
        fx = Fixture("runlog")
        self.addCleanup(fx.cleanup)
        mpath = fx.add_run_log_run()
        before = fx.snapshot()
        rel = str(mpath.relative_to(fx.base))
        r = fx.run("--stage", f"w26-style cycle={rel}",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(before, fx.snapshot())
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        st = idx["stages"][0]
        self.assertEqual(st["kind"], "manifest")
        facts = st["facts"]
        self.assertTrue(facts["run_log"])
        # verification log PASS/LIMIT lines restated verbatim
        self.assertEqual(facts["pass_lines"],
                         ["PASS synthetic registry-exact full-state "
                          "reload cycle",
                          "PASS synthetic guest ExitProcess(0), rc0; "
                          "strict remains false: status guest-exit"])
        self.assertEqual(facts["limits"],
                         ["LIMIT synthetic legacy restoration is "
                          "explicit; not automatic"])
        self.assertEqual(facts["verify_log"]["sha256"],
                         sha((fx.base / "build/run-log/run-xyz1234/"
                              "verify-final.log").read_bytes()))
        # string-observation review restated verbatim, stage-level
        self.assertEqual(facts["review"]["observations"],
                         ["Authored synthetic observation: reloaded "
                          "camp visible."])
        self.assertEqual(facts["review"]["not_claimed"], ["combat"])
        self.assertEqual(facts["review"]["acceptance"],
                         "authored synthetic acceptance line")
        # sealed artifact manifest restated with the run's own entries
        self.assertEqual(facts["seal"]["entries"], 2)
        self.assertEqual(facts["seal"]["canonical_library_sha256"],
                         "cd" * 32)
        # per-image: reviewed name attached only to the verified match
        by_name = {Path(e["path"]).name: e for e in st["entries"]}
        self.assertEqual([e["state"] for e in st["entries"]],
                         ["match", "match"])
        self.assertEqual(by_name["01-shot-named.png"]["run_review"]
                         ["named"], "01-shot-named.png")
        self.assertIsNone(by_name["00-reload-main-menu.png"]
                          .get("run_review"))
        self.assertIsNone(by_name["00-reload-main-menu.png"]
                          .get("visual_observation"))
        # honest banner: distinct-run annotation, no upgrades
        self.assertIn("distinct evidence from a different run "
                      "annotating", html_text)
        self.assertIn("PASS synthetic registry-exact full-state reload "
                      "cycle", html_text)
        self.assertIn("LIMIT synthetic legacy restoration is explicit",
                      html_text)
        self.assertIn("authored synthetic acceptance line", html_text)
        self.assertIn("not a pass", html_text)
        self.assertIn("no newer boot status is claimed", html_text)
        self.assertNotIn("no sibling evidence.json", html_text)

    def test_run_log_observed_single_string_format(self):
        fx = Fixture("runlog-obs")
        self.addCleanup(fx.cleanup)
        mpath = fx.add_run_log_run(review_style="observed")
        rel = str(mpath.relative_to(fx.base))
        r = fx.run("--stage", f"s={rel}", "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        review = idx["stages"][0]["facts"]["review"]
        self.assertEqual(review.get("observed"),
                         "Authored synthetic single observed string.")
        self.assertNotIn("observations", review)
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("Authored synthetic single observed string.",
                      html_text)

    def test_run_log_drifted_png_drops_review_name(self):
        fx = Fixture("runlog-drift")
        self.addCleanup(fx.cleanup)
        mpath = fx.add_run_log_run()
        target = (fx.base / "build/run-log/run-xyz1234/shots-png/"
                          "01-shot-named.png")
        target.write_bytes(make_png(2, 2, b"\xff\x00\x00"))
        rel = str(mpath.relative_to(fx.base))
        r = fx.run("--stage", f"s={rel}", "--out", str(fx.out))
        self.assertEqual(r.returncode, 1)
        idx = json.loads((fx.out / "index.json").read_text(encoding="utf-8"))
        st = idx["stages"][0]
        by_name = {Path(e["path"]).name: e for e in st["entries"]}
        self.assertEqual(by_name["01-shot-named.png"]["state"], "drifted")
        self.assertIsNone(by_name["01-shot-named.png"].get("run_review"))
        # stage-level facts are still restated (they are the run's own
        # words, not attached to any image)
        self.assertTrue(st["facts"]["run_log"])
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertNotIn("named by the run's own visual review",
                         html_text.replace("&#x27;", "'"))

    def test_manifest_without_any_run_files_still_makes_no_claims(self):
        fx = Fixture("runlog-none")
        self.addCleanup(fx.cleanup)
        fx.add_manifest_stage(sibling=False)
        r = fx.run("--stage", "s=build/w22-world-unit/gfx/run-test1234/"
                              "screenshots.json",
                   "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("no sibling evidence.json", html_text)


class ParentLogAdapterTest(unittest.TestCase):
    """The parent-log supplement over a synthetic bridge-exit-style run
    tree: a shared parent verification log contributes only the lines
    naming this run exactly, its well-shaped STATE rows bind to the
    matching verified captures, and a shared plain-text parent review
    stays at stage level."""

    def test_parent_log_gated_and_state_rows_bound(self):
        fx = Fixture("parentlog")
        self.addCleanup(fx.cleanup)
        mpath = fx.add_bridge_exit_run()
        before = fx.snapshot()
        rel = str(mpath.relative_to(fx.base))
        r = fx.run("--stage", f"bridge run={rel}", "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(before, fx.snapshot())
        idx = json.loads((fx.out / "index.json").read_text(
            encoding="utf-8"))
        st = idx["stages"][0]
        self.assertEqual(st["kind"], "manifest")
        facts = st["facts"]
        self.assertTrue(facts["run_log"])
        # only the lines naming this run exactly, in log order
        pl = facts["parent_log"]
        self.assertEqual(
            pl["lines"],
            ["PASS exit-route-t1234567 exact accepted closure",
             "STATE exit-route-t1234567 loaded-world tile 100 200 "
             "level 1",
             "STATE exit-route-t1234567 cross-2 tile 300 400 level 1",
             "STATE exit-route-t1234567 cross-3 tile 500 600 level 2",
             "STATE exit-route-t1234567 odd label 9 9",
             "PASS exit-route-t1234567 3 pixel-exact screenshots"])
        self.assertEqual(pl["sha256"], sha(
            (fx.base / "build/bridge-exit/verify-final.log")
            .read_bytes()))
        self.assertEqual([row["label"] for row in pl["state_rows"]],
                         ["loaded-world", "cross-2", "cross-3"])
        joined = " ".join(pl["lines"])
        for excluded in ("sibling99", "RESULT", "EXACT TRANSITION",
                         "shared note"):
            self.assertNotIn(excluded, joined)
        # shared plain-text review: stage level only, hash-verified
        pr = facts["parent_review"]
        self.assertEqual(
            pr["lines"],
            ["Authored shared review covering both routes.",
             "Run2 frame01-cross-2: authored synthetic observation."])
        self.assertEqual(pr["sha256"], sha(
            (fx.base / "build/bridge-exit/visual-review.txt")
            .read_bytes()))
        self.assertEqual(facts["seal"]["canonical_library_sha256"],
                         "cd" * 32)
        # per-image: STATE rows bound by exact stem equality on
        # verified matches; the malformed row is never bound
        by_name = {Path(e["path"]).name: e for e in st["entries"]}
        self.assertEqual([e["state"] for e in st["entries"]],
                         ["match"] * 3)
        self.assertEqual(by_name["01-cross-2.png"]["parent_state_row"]
                         ["level"], "1")
        self.assertEqual(by_name["01-cross-2.png"]["parent_state_row"]
                         ["x_tile"], "300")
        self.assertEqual(by_name["02-cross-3.png"]["parent_state_row"]
                         ["level"], "2")
        self.assertEqual(by_name["00-loaded-world.png"]
                         ["parent_state_row"]["y_tile"], "200")
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("STATE exit-route-t1234567 cross-3 tile 500 600 "
                      "level 2", html_text)
        self.assertIn("name this run exactly", html_text)
        self.assertIn("Authored shared review covering both routes.",
                      html_text)
        self.assertNotIn("sibling99", html_text)
        self.assertNotIn("EXACT TRANSITION", html_text)

    def test_malformed_state_line_restated_never_bound(self):
        fx = Fixture("parentlog-shape")
        self.addCleanup(fx.cleanup)
        mpath = fx.add_bridge_exit_run()
        rel = str(mpath.relative_to(fx.base))
        r = fx.run("--stage", f"s={rel}", "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        idx = json.loads((fx.out / "index.json").read_text(
            encoding="utf-8"))
        st = idx["stages"][0]
        pl = st["facts"]["parent_log"]
        # the malformed line is restated verbatim (it names the run and
        # carries a known marker) but parses to no state row
        self.assertIn("STATE exit-route-t1234567 odd label 9 9",
                      pl["lines"])
        self.assertNotIn("odd", [row["label"]
                                 for row in pl["state_rows"]])
        self.assertTrue(all(e.get("parent_state_row", {}).get("label")
                            != "odd" for e in st["entries"]))

    def test_own_log_and_review_block_supplements(self):
        fx = Fixture("parentlog-own")
        self.addCleanup(fx.cleanup)
        mpath = fx.add_bridge_exit_run(own_log=True)
        rel = str(mpath.relative_to(fx.base))
        r = fx.run("--stage", f"s={rel}", "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        idx = json.loads((fx.out / "index.json").read_text(
            encoding="utf-8"))
        facts = idx["stages"][0]["facts"]
        # a run that publishes its own log and review (w26/w29 layout)
        # gains nothing from the parent directory
        self.assertIsNotNone(facts["verify_log"])
        self.assertIsNotNone(facts["review"])
        self.assertIsNone(facts["parent_log"])
        self.assertIsNone(facts["parent_review"])
        self.assertEqual(facts["pass_lines"],
                         ["PASS own synthetic run log line"])
        self.assertEqual(facts["review"]["observations"],
                         ["Authored own review observation."])

    def test_drifted_png_drops_parent_state_row(self):
        fx = Fixture("parentlog-drift")
        self.addCleanup(fx.cleanup)
        mpath = fx.add_bridge_exit_run(drift="02-cross-3.png")
        rel = str(mpath.relative_to(fx.base))
        r = fx.run("--stage", f"s={rel}", "--out", str(fx.out))
        self.assertEqual(r.returncode, 1)
        idx = json.loads((fx.out / "index.json").read_text(
            encoding="utf-8"))
        st = idx["stages"][0]
        by_name = {Path(e["path"]).name: e for e in st["entries"]}
        self.assertEqual(by_name["02-cross-3.png"]["state"], "drifted")
        self.assertIsNone(by_name["02-cross-3.png"]
                          .get("parent_state_row"))
        # stage-level facts are still restated (they are the parent
        # log's own words, not attached to any image)
        self.assertTrue(st["facts"]["parent_log"])
        self.assertEqual(by_name["01-cross-2.png"]["parent_state_row"]
                         ["level"], "1")


class CombatRecordAdapterTest(unittest.TestCase):
    """The combat-record adapter over a synthetic w33-combat-observation
    style run tree: the run's own validated combat record restated
    verbatim (and seal-validated against the run's own artifact seal),
    per-label observations bound to verified captures only, and the
    parent log's unnamed lines never attached."""

    def test_combat_record_restated_and_bound_to_verified_captures(self):
        fx = Fixture("combat")
        self.addCleanup(fx.cleanup)
        mpath = fx.add_combat_observe_run()
        before = fx.snapshot()
        rel = str(mpath.relative_to(fx.base))
        r = fx.run("--stage", f"combat run={rel}", "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(before, fx.snapshot())
        idx = json.loads((fx.out / "index.json").read_text(
            encoding="utf-8"))
        st = idx["stages"][0]
        self.assertEqual(st["kind"], "manifest")
        facts = st["facts"]
        self.assertTrue(facts["run_log"])
        # parent log: every line lacks the run token -> never attached
        self.assertIsNone(facts["parent_log"])
        cr = facts["combat"]
        self.assertEqual(
            cr["classification"],
            "authored synthetic client-observed attack/damage/kill with "
            "persisted experience corroboration")
        self.assertEqual(cr["target"]["unit"], "a1b2c3d4")
        self.assertEqual(cr["normalized_health_percent"],
                         [100, 35.9375, 0])
        self.assertEqual((cr["experience_before"],
                          cr["experience_after"]), (0, 33))
        self.assertEqual((cr["save_bytes_before"],
                          cr["save_bytes_after"]), (980, 985))
        self.assertTrue(cr["all_observations_match_target"])
        self.assertIn("no second session reload", " ".join(
            cr["limitations"]))
        # seal-validated against the run's own artifact seal
        self.assertTrue(cr["seal_covered"])
        self.assertEqual(cr["seal_sha256"], sha(
            (fx.base / "build/combat-obs/observe-t1234567/"
             "artifact-seal.json").read_bytes()))
        self.assertEqual([e["state"] for e in st["entries"]],
                         ["match"] * 4)
        # per-capture binding: exact stem/label equality, verified
        # matches only, verbatim owner-record values
        by_name = {Path(e["path"]).name: e for e in st["entries"]}
        tb = by_name["01-target-before.png"]["combat_observation"]
        self.assertEqual((tb["hp_raw"], tb["maxhp_raw"], tb["mode"]),
                         ("32768", "32768", "1"))
        am = by_name["02-attack-mid.png"]["combat_observation"]
        self.assertEqual((am["hp_raw"], am["maxhp_raw"], am["mode"]),
                         ("11776", "32768", "3"))
        ae = by_name["03-attack-end.png"]["combat_observation"]
        self.assertEqual((ae["hp_raw"], ae["mode"]), ("0", "12"))
        self.assertEqual(ae["combat_sha256"], cr["sha256"])
        self.assertIsNone(by_name["00-loaded-world.png"]
                          .get("combat_observation"))
        # stage banner: one validated attack, never general acceptance,
        # the record itself claims no reload (a later owner's verified
        # reload stage keeps its own scope; these limitations stay)
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertIn("authored synthetic client-observed "
                      "attack/damage/kill", html_text)
        self.assertIn("not a general combat-system acceptance", html_text)
        self.assertIn("this record claims no second-session reload of "
                      "the combat save", html_text)
        self.assertIn("recorded scope applies",
                      html_text)
        self.assertIn("[100, 35.9375, 0]", html_text)
        self.assertIn("own immutable artifact "
                      "seal", html_text)
        # run's own plain-text review: stage level, verbatim
        self.assertIn("images alone are not proof", html_text)
        # parent-log lines naming no run are nowhere attached
        self.assertNotIn("health32768 ->0", html_text)
        self.assertNotIn("PLAYER target-before", html_text)

    def test_drifted_capture_drops_combat_binding_record_restated(self):
        fx = Fixture("combat-drift")
        self.addCleanup(fx.cleanup)
        mpath = fx.add_combat_observe_run(drift="02-attack-mid.png")
        rel = str(mpath.relative_to(fx.base))
        r = fx.run("--stage", f"s={rel}", "--out", str(fx.out))
        self.assertEqual(r.returncode, 1)
        idx = json.loads((fx.out / "index.json").read_text(
            encoding="utf-8"))
        st = idx["stages"][0]
        by_name = {Path(e["path"]).name: e for e in st["entries"]}
        self.assertEqual(by_name["02-attack-mid.png"]["state"], "drifted")
        self.assertIsNone(by_name["02-attack-mid.png"]
                          .get("combat_observation"))
        # still-verified captures keep their bindings
        self.assertEqual(by_name["01-target-before.png"]
                         ["combat_observation"]["hp_raw"], "32768")
        # stage-level record facts remain (the record's own words,
        # not attached to any image)
        self.assertEqual(st["facts"]["combat"]["normalized_health_percent"],
                         [100, 35.9375, 0])

    def test_malformed_combat_record_restates_nothing_combat(self):
        fx = Fixture("combat-bad")
        self.addCleanup(fx.cleanup)
        mpath = fx.add_combat_observe_run(corrupt_record=True)
        rel = str(mpath.relative_to(fx.base))
        r = fx.run("--stage", f"s={rel}", "--out", str(fx.out))
        self.assertEqual(r.returncode, 0, r.stderr)
        idx = json.loads((fx.out / "index.json").read_text(
            encoding="utf-8"))
        st = idx["stages"][0]
        # a record that does not parse as the recorded shape
        # contributes no combat facts and binds nothing
        self.assertIsNone(st["facts"]["combat"])
        self.assertTrue(all(not e.get("combat_observation")
                            for e in st["entries"]))
        html_text = (fx.out / "index.html").read_text(encoding="utf-8")
        self.assertNotIn("combat classification (verbatim)", html_text)
        # the run's other own files are still restated
        self.assertIn("images alone are not proof", html_text)
        self.assertTrue(st["facts"]["run_log"])


def run_input_snapshot(run: Path, png_dir: str, frozen_stage: str) -> dict:
    """Hashes of every file the tool reads from one w26/w29-style run:
    the PNG manifest and its PNGs, the frozen PPM sources, and the
    run's own verification log, visual review and sealed manifest."""
    rels = [f"{png_dir}/manifest.json", "verify-final.log",
            "visual-review.json", "manifest.json"]
    rels += sorted(str(p.relative_to(run))
                   for p in (run / png_dir).glob("*.png"))
    rels += sorted(str(p.relative_to(run)) for p in
                   (run / "frozen" / "build" / frozen_stage
                    / "entry.shots").glob("*.ppm"))
    rels.append(f"frozen/build/{frozen_stage}/entry.frame.ppm")
    return {r: sha((run / r).read_bytes()) for r in rels}


@unittest.skipUnless(W26_F1_MANIFEST.is_file() and W26_F2_MANIFEST.is_file(),
                     "real build/w26-registry-reload full-state manifests "
                     "not present")
class RealW26FullStateTest(unittest.TestCase):
    """The real immutable w26 full-state cycles, read-only, temp out."""

    def test_real_fullstate_cycles_match_and_annotate(self):
        before = {**run_input_snapshot(W26_RUN1, "fullstate1-png",
                                       "fullstate1"),
                  **run_input_snapshot(W26_RUN2, "fullstate2-png",
                                       "fullstate2")}
        with tempfile.TemporaryDirectory(
                prefix="progress_gallery_w26_") as tmp:
            out = Path(tmp) / "out"
            r = subprocess.run(
                [sys.executable, str(TOOL),
                 "--stage",
                 "w26 fullstate1: registry-exact full-state reload cycle"
                 "=build/w26-registry-reload/run-kwkc5589/fullstate1-png/"
                 "manifest.json",
                 "--stage",
                 "w26 fullstate2: second fresh full-state cycle"
                 "=build/w26-registry-reload/final-1zx9tpki/"
                 "fullstate2-png/manifest.json",
                 "--root", str(ROOT), "--out", str(out)],
                capture_output=True, text=True, cwd=str(ROOT))
            self.assertEqual(r.returncode, 0, r.stderr)
            idx = json.loads((out / "index.json").read_text(
                encoding="utf-8"))
            s1, s2 = idx["stages"]
            for st in (s1, s2):
                self.assertEqual(st["kind"], "manifest")
                self.assertTrue(st["facts"]["run_log"])
                self.assertEqual([e["state"] for e in st["entries"]],
                                 ["match"] * 7)
                for ent in st["entries"]:
                    self.assertEqual(ent["source"]["state"], "match")
                    self.assertTrue(ent["pixel_exact"])
                # the run's own words, restated verbatim
                self.assertIn("PASS all9 registry values exact "
                              "type/bytes before/after",
                              " ".join(st["facts"]["pass_lines"]))
                self.assertEqual(st["facts"]["limits"],
                                 ["LIMIT legacy type7 restoration is "
                                  "explicit/evidence-backed; not "
                                  "automatic recovery of ambiguous "
                                  "exports"])
                self.assertEqual(st["facts"]["seal"]
                                 ["canonical_library_sha256"],
                                 "7fcfcedf741c1ac26b278a61d83b9517713ce"
                                 "12e7cb77abda3bdb7428dd0e495")
            # cycle 1 review: three named captures; not_claimed restated
            n1 = {Path(e["path"]).name for e in s1["entries"]
                  if e.get("run_review")}
            self.assertEqual(n1, {"01-saved-character-list.png",
                                  "03-reloaded-movement.png",
                                  "05-second-save-exit.png"})
            self.assertIn("strict returned-entry pass",
                          s1["facts"]["review"]["not_claimed"])
            # cycle 2 review: single-string observed format, one name
            n2 = {Path(e["path"]).name for e in s2["entries"]
                  if e.get("run_review")}
            self.assertEqual(n2, {"03-reloaded-movement.png"})
            self.assertIn("Actual player in loaded camp",
                          s2["facts"]["review"]["observed"])
            self.assertIn("PASS second fresh full-state cycle from first "
                          "replay output",
                          " ".join(s2["facts"]["pass_lines"]))
            html_text = (out / "index.html").read_text(encoding="utf-8")
            self.assertIn("distinct evidence from a different run "
                          "annotating", html_text)
            self.assertIn("LIMIT legacy type7 restoration is "
                          "explicit/evidence-backed", html_text)
            self.assertEqual(html_text.count("data:image/png;base64,"), 14)
            self.assertEqual(sorted(p.name for p in out.iterdir()),
                             ["index.html", "index.json"])
        self.assertEqual(
            before,
            {**run_input_snapshot(W26_RUN1, "fullstate1-png", "fullstate1"),
             **run_input_snapshot(W26_RUN2, "fullstate2-png",
                                  "fullstate2")})


@unittest.skipUnless(W29_PANELS_MANIFEST.is_file(),
                     "real build/w29-world-gameplay panels manifest "
                     "not present")
class RealW29PanelsTest(unittest.TestCase):
    """The real sealed w29 panels run, read-only, temp out."""

    def test_real_panels_match_with_inventory_character_facts(self):
        before = run_input_snapshot(W29_RUN, "panels-png", "panels")
        with tempfile.TemporaryDirectory(
                prefix="progress_gallery_w29_") as tmp:
            out = Path(tmp) / "out"
            r = subprocess.run(
                [sys.executable, str(TOOL),
                 "--stage",
                 "w29 panels: inventory/character panels over the loaded "
                 "world"
                 "=build/w29-world-gameplay/run-myj1gums/panels-png/"
                 "manifest.json",
                 "--root", str(ROOT), "--out", str(out)],
                capture_output=True, text=True, cwd=str(ROOT))
            self.assertEqual(r.returncode, 0, r.stderr)
            idx = json.loads((out / "index.json").read_text(
                encoding="utf-8"))
            st = idx["stages"][0]
            self.assertEqual(st["kind"], "manifest")
            self.assertTrue(st["facts"]["run_log"])
            self.assertEqual([e["state"] for e in st["entries"]],
                             ["match"] * 11)
            for ent in st["entries"]:
                self.assertEqual(ent["source"]["state"], "match")
                self.assertTrue(ent["pixel_exact"])
            # the run's own panel acceptance + review, verbatim
            self.assertEqual(st["facts"]["review"]["acceptance"],
                             "Inventory and character panel open-close "
                             "visually verified; player coordinates "
                             "independently unchanged.")
            obs = " ".join(st["facts"]["review"]["observations"])
            self.assertIn("Inventory equipment and backpack panel "
                          "visible at right", obs)
            self.assertIn("Character panel shows SaveHero Barbarian "
                          "level1, Life55/55", obs)
            self.assertIn("panel-induced screen shifts do not imply "
                          "player movement", obs)
            self.assertIn("PASS panel capture points keep same player/"
                          "backpointer at (4873,4228); save-exit clears "
                          "player",
                          " ".join(st["facts"]["pass_lines"]))
            named = {Path(e["path"]).name for e in st["entries"]
                     if e.get("run_review")}
            self.assertEqual(named, {"03-inventory-open.png",
                                     "04-inventory-closed.png",
                                     "05-character-open.png",
                                     "06-character-closed.png",
                                     "07-automap.png"})
            self.assertEqual(st["facts"]["seal"]
                             ["canonical_library_sha256"],
                             "7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb"
                             "77abda3bdb7428dd0e495")
            html_text = (out / "index.html").read_text(encoding="utf-8")
            self.assertIn("Inventory and character panel open-close "
                          "visually verified", html_text)
            self.assertEqual(html_text.count("data:image/png;base64,"), 11)
            self.assertEqual(sorted(p.name for p in out.iterdir()),
                             ["index.html", "index.json"])
        self.assertEqual(before,
                         run_input_snapshot(W29_RUN, "panels-png",
                                            "panels"))


def bridge_input_snapshot(run: Path) -> dict:
    """Hashes of every file the tool reads from one bridge-exit run:
    the PNG manifest, its PNGs, the frozen PPM sources, the run's own
    sealed artifact manifest, and the parent task's shared verification
    log and plain-text visual review."""
    rels = ["exit-png/manifest.json", "manifest.json",
            "../verify-final.log", "../visual-review.txt"]
    rels += sorted(str(p.relative_to(run))
                   for p in (run / "exit-png").glob("*.png"))
    rels += sorted(str(p.relative_to(run)) for p in
                   (run / "frozen" / "build" / "exit" / "entry.shots")
                   .glob("*.ppm"))
    rels.append("frozen/build/exit/entry.frame.ppm")
    return {r: sha((run / r).read_bytes()) for r in rels}


@unittest.skipUnless(W32_BRIDGE_MANIFEST.is_file(),
                     "real build/w32-bridge-exit exit-route manifest "
                     "not present")
class RealW32BridgeExitTest(unittest.TestCase):
    """The real immutable successful bridge-exit run (level1 -> level2
    transition evidence), strictly read-only, temp out."""

    def test_real_bridge_run_match_with_level_transition_rows(self):
        before = bridge_input_snapshot(W32_BRIDGE_RUN)
        with tempfile.TemporaryDirectory(
                prefix="progress_gallery_w32bx_") as tmp:
            out = Path(tmp) / "out"
            r = subprocess.run(
                [sys.executable, str(TOOL),
                 "--stage",
                 "Blood Moor reached: w32-bridge-exit successful run "
                 "exit-route-f1rfnj5v (owner verify.py: PASS EXACT "
                 "TRANSITION level1 (4999,4244) -> level2 (5019,4245); "
                 "final (5038,4246) level2; same player/path/owner)"
                 "=build/w32-bridge-exit/exit-route-f1rfnj5v/exit-png/"
                 "manifest.json",
                 "--root", str(ROOT), "--out", str(out)],
                capture_output=True, text=True, cwd=str(ROOT))
            self.assertEqual(r.returncode, 0, r.stderr)
            idx = json.loads((out / "index.json").read_text(
                encoding="utf-8"))
            st = idx["stages"][0]
            self.assertEqual(st["kind"], "manifest")
            self.assertTrue(st["facts"]["run_log"])
            self.assertEqual([e["state"] for e in st["entries"]],
                             ["match"] * 21)
            for ent in st["entries"]:
                self.assertEqual(ent["source"]["state"], "match")
                self.assertTrue(ent["pixel_exact"])
            # the parent task's verification log, gated to this run
            pl = st["facts"]["parent_log"]
            self.assertEqual(len(pl["lines"]), 22)
            self.assertEqual(len(pl["state_rows"]), 17)
            joined = " ".join(pl["lines"])
            self.assertIn("PASS exit-route-f1rfnj5v exact accepted "
                          "closure and full state; only private "
                          "read-only observer delta", joined)
            self.assertIn("PASS exit-route-f1rfnj5v room backlink and "
                          "position containment; registry9 unchanged; "
                          "SaveHero980 input/output checksums valid",
                          joined)
            for excluded in ("_qhiwy9n", "ztxvqqqn", "RESULT",
                             "EXACT TRANSITION"):
                self.assertNotIn(excluded, joined)
            self.assertEqual(pl["sha256"], sha(
                (W32_BRIDGE_RUN / "../verify-final.log").read_bytes()))
            # exact transition rows bound to the matching captures
            by_name = {Path(e["path"]).name: e for e in st["entries"]}
            self.assertEqual(by_name["13-cross-2.png"]
                             ["parent_state_row"]["level"], "1")
            self.assertEqual(by_name["13-cross-2.png"]
                             ["parent_state_row"]["x_tile"], "4999")
            self.assertEqual(by_name["14-cross-3.png"]
                             ["parent_state_row"]["level"], "2")
            self.assertEqual(by_name["14-cross-3.png"]
                             ["parent_state_row"]["x_tile"], "5019")
            self.assertEqual(by_name["16-route-map.png"]
                             ["parent_state_row"]["level"], "2")
            self.assertEqual(by_name["18-pause.png"]
                             ["parent_state_row"]["y_tile"], "4246")
            n_rows = sum(1 for e in st["entries"]
                         if e.get("parent_state_row"))
            self.assertEqual(n_rows, 17)
            # run's own seal + shared parent review, restated verbatim
            self.assertEqual(st["facts"]["seal"]
                             ["canonical_library_sha256"],
                             "7fcfcedf741c1ac26b278a61d83b9517713ce"
                             "12e7cb77abda3bdb7428dd0e495")
            pr = st["facts"]["parent_review"]
            self.assertIn("Frame16-route-map: visible Blood Moor label",
                          " ".join(pr["lines"]))
            self.assertIn("No deliberate attack/kill or validated "
                          "health-memory claim",
                          " ".join(pr["lines"]))
            html_text = (out / "index.html").read_text(encoding="utf-8")
            self.assertIn("STATE exit-route-f1rfnj5v cross-3 tile 5019 "
                          "4245 level 2", html_text)
            self.assertEqual(html_text.count("data:image/png;base64,"),
                             21)
            self.assertEqual(sorted(p.name for p in out.iterdir()),
                             ["index.html", "index.json"])
        self.assertEqual(before, bridge_input_snapshot(W32_BRIDGE_RUN))


def combat_input_snapshot(run: Path) -> dict:
    """Hashes of every file the tool reads from the sealed w33 combat
    run: the PNG manifest and its PNGs, the frozen PPM sources, the
    run's own sealed artifact manifest, its immutable artifact seal,
    its validated combat record, its plain-text visual review, and the
    parent task's shared verification log."""
    rels = ["observe-png/manifest.json", "manifest.json",
            "artifact-seal.json", "combat-result.json",
            "visual-review.txt", "../verify-final.log"]
    rels += sorted(str(p.relative_to(run))
                   for p in (run / "observe-png").glob("*.png"))
    rels += sorted(str(p.relative_to(run)) for p in
                   (run / "frozen" / "build" / "observe" / "entry.shots")
                   .glob("*.ppm"))
    rels.append("frozen/build/observe/entry.frame.ppm")
    return {r: sha((run / r).read_bytes()) for r in rels}


COMBAT_STAGE_LABEL = (
    "Blood Moor combat: w33-combat-observation run observe-0xvelqfy "
    "(owner verify.py: PASS Blood Moor target type1/id14/class5 same "
    "unit/path/stat owner: health32768 ->11776 ->0, mode12 corpse; "
    "player attack mode7; persisted experience0 ->33)")


@unittest.skipUnless(W33_COMBAT_MANIFEST.is_file(),
                     "real build/w33-combat-observation observe-0xvelqfy "
                     "manifest not present")
class RealW33CombatTest(unittest.TestCase):
    """The real immutable sealed w33 combat run (one bounded deliberate
    attack with validated normalized health and persisted experience),
    strictly read-only, temp out."""

    def test_real_combat_run_match_with_owner_record_facts(self):
        before = combat_input_snapshot(W33_COMBAT_RUN)
        with tempfile.TemporaryDirectory(
                prefix="progress_gallery_w33cob_") as tmp:
            out = Path(tmp) / "out"
            r = subprocess.run(
                [sys.executable, str(TOOL),
                 "--stage",
                 f"{COMBAT_STAGE_LABEL}"
                 "=build/w33-combat-observation/observe-0xvelqfy/"
                 "observe-png/manifest.json",
                 "--root", str(ROOT), "--out", str(out)],
                capture_output=True, text=True, cwd=str(ROOT))
            self.assertEqual(r.returncode, 0, r.stderr)
            idx = json.loads((out / "index.json").read_text(
                encoding="utf-8"))
            st = idx["stages"][0]
            self.assertEqual(st["kind"], "manifest")
            self.assertEqual(st["label"], COMBAT_STAGE_LABEL)
            self.assertTrue(st["facts"]["run_log"])
            self.assertEqual([e["state"] for e in st["entries"]],
                             ["match"] * 26)
            for ent in st["entries"]:
                self.assertEqual(ent["source"]["state"], "match")
                self.assertTrue(ent["pixel_exact"])
            # the run's own validated combat record, verbatim and
            # seal-covered by the run's own 663-entry artifact seal
            cr = st["facts"]["combat"]
            self.assertEqual(
                cr["classification"],
                "validated client-observed attack/damage/kill with "
                "persisted experience corroboration")
            self.assertEqual(cr["normalized_health_percent"],
                             [100, 100, 35.9375, 0, 0])
            self.assertEqual((cr["experience_before"],
                              cr["experience_after"]), (0, 33))
            self.assertEqual((cr["save_bytes_before"],
                              cr["save_bytes_after"]), (980, 985))
            self.assertEqual(cr["target"]["visible_name"], "Zombie")
            self.assertEqual((cr["target"]["type"], cr["target"]["id"],
                              cr["target"]["class"]), (1, 14, 5))
            self.assertTrue(cr["all_observations_match_target"])
            self.assertTrue(cr["seal_covered"])
            self.assertEqual(cr["sha256"],
                             sha((W33_COMBAT_RUN
                                  / "combat-result.json").read_bytes()))
            self.assertIn("No second session reload of combat save or "
                          "broader combat-system acceptance.",
                          " ".join(cr["limitations"]))
            # the exact health sequence bound to the five combat
            # captures, hash-gated, verbatim owner-record values
            by_name = {Path(e["path"]).name: e for e in st["entries"]}
            self.assertEqual(
                by_name["18-target-before.png"]["combat_observation"]
                ["hp_raw"], "32768")
            self.assertEqual(
                by_name["20-attack-mid.png"]["combat_observation"]
                ["hp_raw"], "11776")
            self.assertEqual(
                by_name["20-attack-mid.png"]["combat_observation"]
                ["maxhp_raw"], "32768")
            self.assertEqual(
                by_name["21-attack-end.png"]["combat_observation"]
                ["hp_raw"], "0")
            self.assertEqual(
                by_name["21-attack-end.png"]["combat_observation"]
                ["mode"], "12")
            self.assertEqual(
                by_name["22-attack-released.png"]["combat_observation"]
                ["presents"], "2291")
            n_bound = sum(1 for e in st["entries"]
                          if e.get("combat_observation"))
            self.assertEqual(n_bound, 5)
            # no run-log/parent-log PASS line names this run: the
            # exact-name gate attaches nothing from the parent log
            self.assertIsNone(st["facts"]["parent_log"])
            # the run's own plain-text review, stage level, verbatim
            ortx = st["facts"]["own_review"]
            self.assertIn("images alone are not proof",
                          " ".join(ortx["lines"]))
            self.assertEqual(ortx["sha256"], sha(
                (W33_COMBAT_RUN / "visual-review.txt").read_bytes()))
            # the run's own sealed artifact manifest (389 entries) with
            # the canonical library
            self.assertEqual(st["facts"]["seal"]["entries"], 389)
            self.assertEqual(st["facts"]["seal"]
                             ["canonical_library_sha256"],
                             "7fcfcedf741c1ac26b278a61d83b9517713ce"
                             "12e7cb77abda3bdb7428dd0e495")
            html_text = (out / "index.html").read_text(encoding="utf-8")
            self.assertIn("[100, 100, 35.9375, 0, 0]", html_text)
            self.assertIn("not a general combat-system acceptance",
                          html_text)
            self.assertIn("this record claims no second-session reload "
                          "of the combat save", html_text)
            self.assertIn("images alone are not proof", html_text)
            self.assertEqual(html_text.count("data:image/png;base64,"),
                             26)
            self.assertEqual(sorted(p.name for p in out.iterdir()),
                             ["index.html", "index.json"])
        self.assertEqual(before, combat_input_snapshot(W33_COMBAT_RUN))


def reload_input_snapshot(run: Path, own_review: bool) -> dict:
    """Hashes of every file the tool reads from one sealed reload run
    (w36-combat-reload / w38-gameplay-loop run-3 layout): the PNG
    manifest and its PNGs, the frozen PPM sources, the run's own
    sealed artifact manifest and immutable artifact seal, the run's
    own plain-text visual review when it publishes one, and the parent
    task's shared verification log and verify script."""
    rels = ["observe-png/manifest.json", "manifest.json",
            "artifact-seal.json", "../verify-final.log", "../verify.py"]
    if own_review:
        rels.append("visual-review.txt")
    rels += sorted(str(p.relative_to(run))
                   for p in (run / "observe-png").glob("*.png"))
    rels += sorted(str(p.relative_to(run)) for p in
                   (run / "frozen" / "build" / "observe" / "entry.shots")
                   .glob("*.ppm"))
    rels.append("frozen/build/observe/entry.frame.ppm")
    return {r: sha((run / r).read_bytes()) for r in rels}


W36_RELOAD_STAGE_LABEL = (
    "XP33 combat-save reload: w36-combat-reload run reload-sh4st9x9 "
    "(owner verify.py: PASS live loaded-world present762 XP33 "
    "unit7e1c2500 class4/id1 level1 tile4873,4228; PASS live "
    "reload-stable present822 XP33 unit7e1c2500 class4/id1 level1 "
    "tile4873,4228; PASS live pause present843 XP33 unit7e1c2500 "
    "class4/id1 level1 tile4873,4228; PASS independent bitstream save "
    "XP33 ->33, input/output985 checksum-valid; PASS scoped "
    "reload/resave XP33 established; no further combat or general "
    "persistence claim; run's own review: XP is established by "
    "read-only telemetry, not inferred from UI; one scoped "
    "reload/resave, not general persistence acceptance, no second "
    "kill)")


@unittest.skipUnless(W36_RELOAD_MANIFEST.is_file(),
                     "real build/w36-combat-reload reload-sh4st9x9 "
                     "manifest not present")
class RealW36ReloadTest(unittest.TestCase):
    """The real immutable sealed w36 XP33 reload run (the w33 combat
    save reloaded and re-saved; experience 33 restated live at
    loaded-world/reload-stable/pause from the run's own telemetry,
    never from pixels), strictly read-only, temp out."""

    def test_real_reload_run_match_with_own_seal_and_review(self):
        before = reload_input_snapshot(W36_RELOAD_RUN, own_review=True)
        with tempfile.TemporaryDirectory(
                prefix="progress_gallery_w36rel_") as tmp:
            out = Path(tmp) / "out"
            r = subprocess.run(
                [sys.executable, str(TOOL),
                 "--stage",
                 f"{W36_RELOAD_STAGE_LABEL}"
                 "=build/w36-combat-reload/reload-sh4st9x9/observe-png/"
                 "manifest.json",
                 "--root", str(ROOT), "--out", str(out)],
                capture_output=True, text=True, cwd=str(ROOT))
            self.assertEqual(r.returncode, 0, r.stderr)
            idx = json.loads((out / "index.json").read_text(
                encoding="utf-8"))
            st = idx["stages"][0]
            self.assertEqual(st["kind"], "manifest")
            self.assertEqual(st["label"], W36_RELOAD_STAGE_LABEL)
            self.assertTrue(st["facts"]["run_log"])
            self.assertEqual([e["state"] for e in st["entries"]],
                             ["match"] * 7)
            for ent in st["entries"]:
                self.assertEqual(ent["source"]["state"], "match")
                self.assertTrue(ent["pixel_exact"])
            # no evidence.json anywhere and none invented: the facts
            # are the run's own sealed artifact manifest plus its own
            # plain-text visual review; no parent-log line names this
            # run exactly, so none may attach
            self.assertIsNone(st["facts"]["verify_log"])
            self.assertIsNone(st["facts"]["parent_log"])
            self.assertIsNone(st["facts"]["combat"])
            self.assertIsNone(st["facts"]["parent_review"])
            seal = st["facts"]["seal"]
            self.assertEqual(seal["entries"], 389)
            self.assertEqual(seal["canonical_library_sha256"],
                             "7fcfcedf741c1ac26b278a61d83b9517713ce"
                             "12e7cb77abda3bdb7428dd0e495")
            ortx = st["facts"]["own_review"]
            self.assertIn("XP is established by read-only telemetry, "
                          "not inferred from UI",
                          " ".join(ortx["lines"]))
            self.assertEqual(ortx["sha256"], sha(
                (W36_RELOAD_RUN / "visual-review.txt").read_bytes()))
            # no per-image fact is inferred: no capture on this stage
            # carries any combat/state/review binding
            for ent in st["entries"]:
                for key in ("combat_observation", "world_row",
                            "parent_state_row", "visual_observation",
                            "run_review"):
                    self.assertIsNone(ent.get(key))
            html_text = (out / "index.html").read_text(encoding="utf-8")
            self.assertIn("no further combat or general persistence "
                          "claim", html_text)
            self.assertIn("XP is established by read-only telemetry",
                          html_text)
            self.assertIn("its own sealed artifact manifest", html_text)
            self.assertIn("no verify-final.log in the run directory",
                          html_text)
            self.assertNotIn("combat classification (verbatim)",
                             html_text)
            self.assertEqual(html_text.count("data:image/png;base64,"),
                             7)
            self.assertEqual(sorted(p.name for p in out.iterdir()),
                             ["index.html", "index.json"])
        self.assertEqual(before,
                         reload_input_snapshot(W36_RELOAD_RUN,
                                               own_review=True))


W38_RUN3_STAGE_LABEL = (
    "Damaged-state reload: w38-gameplay-loop run run-3-jogq0ejb "
    "(owner verify.py: PASS run3 loaded-world present762 live "
    "HP12800/14080 XP33; PASS run3 reload-stable present822 live "
    "HP12800/14080 XP33; PASS run3 pause present843 live "
    "HP12800/14080 XP33; PASS run3 independent resave HP 12921 -> "
    "12921 XP 33 -> 33; PASS exactly three bounded runs; no further "
    "boot; intended outgoing combat remains unproved; owner records "
    "distinguish saved bitstream HP 12921/14080 (independent save "
    "parse) from live client-observed HP 12800/14080 (read-only "
    "telemetry), never inferred from pixels; reloads run-2-s2koarx1's "
    "damaged saved state; no second kill, no outgoing-hit claim, XP "
    "stays 33)")


@unittest.skipUnless(W38_RUN3_MANIFEST.is_file(),
                     "real build/w38-gameplay-loop run-3-jogq0ejb "
                     "manifest not present")
class RealW38Run3ReloadTest(unittest.TestCase):
    """The real immutable sealed w38 damaged-state reload run (run-3
    reloading run-2's damaged saved state), strictly read-only, temp
    out."""

    def test_real_run3_parent_log_lines_and_exact_name_gate(self):
        before = reload_input_snapshot(W38_RUN3_RUN, own_review=False)
        with tempfile.TemporaryDirectory(
                prefix="progress_gallery_w38r3_") as tmp:
            out = Path(tmp) / "out"
            r = subprocess.run(
                [sys.executable, str(TOOL),
                 "--stage",
                 f"{W38_RUN3_STAGE_LABEL}"
                 "=build/w38-gameplay-loop/run-3-jogq0ejb/observe-png/"
                 "manifest.json",
                 "--root", str(ROOT), "--out", str(out)],
                capture_output=True, text=True, cwd=str(ROOT))
            self.assertEqual(r.returncode, 0, r.stderr)
            idx = json.loads((out / "index.json").read_text(
                encoding="utf-8"))
            st = idx["stages"][0]
            self.assertEqual(st["kind"], "manifest")
            self.assertEqual(st["label"], W38_RUN3_STAGE_LABEL)
            self.assertTrue(st["facts"]["run_log"])
            self.assertEqual([e["state"] for e in st["entries"]],
                             ["match"] * 7)
            for ent in st["entries"]:
                self.assertEqual(ent["source"]["state"], "match")
                self.assertTrue(ent["pixel_exact"])
            # exactly the three parent-log lines naming this run;
            # sibling-run lines and the owner's "run3 ..." lines name
            # no run exactly and stay excluded
            pl = st["facts"]["parent_log"]
            self.assertEqual(pl["lines"], [
                "PASS run-3-jogq0ejb immutable seal 618 artifacts",
                "PASS run-3-jogq0ejb identical frozen "
                "closure/canonical/seven overlays; full state8; "
                "stable provenance; 180s bound; ExitProcess0 "
                "unresolved0; registry9 unchanged; 7 pixel-exact "
                "captures",
                "PASS run-3-jogq0ejb independent save XP 33 -> 33 "
                "checksums; GCC/Clang each12/12 full parses/exact "
                "roundtrips; 24 valid health observations",
            ])
            self.assertTrue(all(not ln.startswith("PASS run3 ")
                                for ln in pl["lines"]))
            self.assertIsNone(pl["state_rows"])
            self.assertEqual(pl["sha256"], sha(
                (W38_RUN3_RUN.parent
                 / "verify-final.log").read_bytes()))
            # the run's own sealed artifact manifest; no combat
            # record, no review file anywhere in this layout
            seal = st["facts"]["seal"]
            self.assertEqual(seal["entries"], 389)
            self.assertEqual(seal["canonical_library_sha256"],
                             "7fcfcedf741c1ac26b278a61d83b9517713ce"
                             "12e7cb77abda3bdb7428dd0e495")
            self.assertIsNone(st["facts"]["combat"])
            self.assertIsNone(st["facts"]["own_review"])
            self.assertIsNone(st["facts"]["parent_review"])
            self.assertIsNone(st["facts"]["verify_log"])
            html_text = (out / "index.html").read_text(encoding="utf-8")
            # both owner-recorded HP values stay visible, attributed
            # (html-escaped: "->" renders as "-&gt;")
            self.assertIn("HP12800/14080", html_text)
            self.assertIn("HP 12921 -&gt; 12921", html_text)
            # exact-name gate in the rendered page: the owner's
            # "run3 ..." lines appear only inside the stage label
            # (title, nav and stage-label facts row), never as
            # attached parent-log rows (the full label is html-escaped,
            # so count a literal substring of it)
            self.assertEqual(html_text.count(
                "PASS run3 loaded-world"), 3)
            self.assertEqual(html_text.count(
                "parent verification log PASS (verbatim)"), 3)
            self.assertEqual(html_text.count(
                "PASS run-3-jogq0ejb immutable seal 618 artifacts"), 1)
            self.assertIn("lines naming no run are not attached",
                          html_text)
            self.assertEqual(html_text.count("data:image/png;base64,"),
                             7)
            self.assertEqual(sorted(p.name for p in out.iterdir()),
                             ["index.html", "index.json"])
        self.assertEqual(before,
                         reload_input_snapshot(W38_RUN3_RUN,
                                               own_review=False))


W41_RUN3_RUN = (ROOT / "build" / "w41-targeted-gameplay"
                / "run-3-h8x8pmez")
W41_RUN3_MANIFEST = W41_RUN3_RUN / "observe-png" / "manifest.json"

W41_RUN3_STAGE_LABEL = (
    "Second Zombie kill, saved XP 33 -> 66: w41-targeted-gameplay run "
    "run-3-h8x8pmez (owner verify.py: PASS run-3-h8x8pmez ordinary "
    "attack admitted after active same-unit target at2341/2344; id21 "
    "Zombie health32768 ->0 mode12; live/saved XP33 ->66; HP14080 "
    "unchanged; RESULT run-3-h8x8pmez saved HP 14080 -> 14080 XP 33 -> "
    "66; PASS bounded run count 3 ; actual captures and independent "
    "saves verified; no general gameplay acceptance; one bounded "
    "attack on an actively selected same-unit target in the unchanged "
    "frozen closure, not general combat acceptance; distinct run and "
    "target record from the wave-37 combat stage, no cross-run monster "
    "identity equivalence; run1/run2 stayed suppressed in the owner's "
    "own records and are not re-worded here; no fresh-session XP66 "
    "reload is claimed by this gallery — that is a separate boot "
    "owner's pending task)")


@unittest.skipUnless(W41_RUN3_MANIFEST.is_file(),
                     "real build/w41-targeted-gameplay run-3-h8x8pmez "
                     "manifest not present")
class RealW41Run3Test(unittest.TestCase):
    """The real immutable sealed w41 targeted-gameplay run-3 (ordinary
    attack on an actively selected same-unit Zombie target; owner
    records health 32768 -> 0 mode12 and live/saved XP 33 -> 66 with
    HP 14080 unchanged), strictly read-only, temp out."""

    def test_real_run3_parent_log_lines_and_exact_name_gate(self):
        before = reload_input_snapshot(W41_RUN3_RUN, own_review=False)
        with tempfile.TemporaryDirectory(
                prefix="progress_gallery_w41r3_") as tmp:
            out = Path(tmp) / "out"
            r = subprocess.run(
                [sys.executable, str(TOOL),
                 "--stage",
                 f"{W41_RUN3_STAGE_LABEL}"
                 "=build/w41-targeted-gameplay/run-3-h8x8pmez/"
                 "observe-png/manifest.json",
                 "--root", str(ROOT), "--out", str(out)],
                capture_output=True, text=True, cwd=str(ROOT))
            self.assertEqual(r.returncode, 0, r.stderr)
            idx = json.loads((out / "index.json").read_text(
                encoding="utf-8"))
            st = idx["stages"][0]
            self.assertEqual(st["kind"], "manifest")
            self.assertEqual(st["label"], W41_RUN3_STAGE_LABEL)
            self.assertTrue(st["facts"]["run_log"])
            self.assertEqual([e["state"] for e in st["entries"]],
                             ["match"] * 27)
            for ent in st["entries"]:
                self.assertEqual(ent["source"]["state"], "match")
                self.assertTrue(ent["pixel_exact"])
            # exactly the five parent-log lines naming this run (four
            # PASS + one RESULT); the sibling run-1/run-2 lines and the
            # owner's summary "PASS bounded run count 3 ..." line name
            # no run exactly and stay excluded
            pl = st["facts"]["parent_log"]
            self.assertEqual(pl["lines"], [
                "PASS run-3-h8x8pmez immutable seal 662 artifacts",
                "PASS run-3-h8x8pmez frozen closure unchanged except "
                "private gate; canonical/seven overlays; full state8; "
                "stable provenance; 180s bound; ExitProcess0 "
                "unresolved0; registry9 unchanged; 27 pixel-exact "
                "captures",
                "PASS run-3-h8x8pmez independent save XP 33 -> 66 "
                "checksums; GCC/Clang each12/12 full parses/exact "
                "roundtrips; 244 valid health observations",
                "PASS run-3-h8x8pmez ordinary attack admitted after "
                "active same-unit target at2341/2344; id21 Zombie "
                "health32768 ->0 mode12; live/saved XP33 ->66; "
                "HP14080 unchanged",
                "RESULT run-3-h8x8pmez saved HP 14080 -> 14080 "
                "XP 33 -> 66",
            ])
            self.assertFalse(any("run-1-pwcm5p1n" in ln
                                 or "run-2-msd54e21" in ln
                                 for ln in pl["lines"]))
            self.assertIsNone(pl["state_rows"])
            self.assertEqual(pl["sha256"], sha(
                (W41_RUN3_RUN.parent
                 / "verify-final.log").read_bytes()))
            # the run's own sealed artifact manifest; no combat record,
            # no review file anywhere in this layout, no run log of
            # its own
            seal = st["facts"]["seal"]
            self.assertEqual(seal["entries"], 389)
            self.assertEqual(seal["canonical_library_sha256"],
                             "7fcfcedf741c1ac26b278a61d83b9517713ce"
                             "12e7cb77abda3bdb7428dd0e495")
            self.assertIsNone(st["facts"]["combat"])
            self.assertIsNone(st["facts"]["own_review"])
            self.assertIsNone(st["facts"]["parent_review"])
            self.assertIsNone(st["facts"]["verify_log"])
            # no per-image fact is inferred: no capture on this stage
            # carries any combat/state/review binding (the parent log
            # has no STATE rows of the exact recorded shape)
            for ent in st["entries"]:
                for key in ("combat_observation", "world_row",
                            "parent_state_row", "visual_observation",
                            "run_review"):
                    self.assertIsNone(ent.get(key))
            html_text = (out / "index.html").read_text(encoding="utf-8")
            # owner-recorded facts restated verbatim in the page
            # (html-escaped: "->" renders as "-&gt;")
            self.assertIn("id21 Zombie health32768 -&gt;0 mode12",
                          html_text)
            self.assertIn("RESULT run-3-h8x8pmez saved HP 14080 -&gt; "
                          "14080 XP 33 -&gt; 66", html_text)
            self.assertIn("lines naming no run are not attached",
                          html_text)
            self.assertEqual(html_text.count(
                "parent verification log PASS (verbatim)"), 4)
            self.assertEqual(html_text.count(
                "parent verification log RESULT (verbatim)"), 1)
            self.assertEqual(html_text.count(
                "PASS run-3-h8x8pmez immutable seal 662 artifacts"), 1)
            self.assertEqual(html_text.count("data:image/png;base64,"),
                             27)
            self.assertEqual(sorted(p.name for p in out.iterdir()),
                             ["index.html", "index.json"])
        self.assertEqual(before,
                         reload_input_snapshot(W41_RUN3_RUN,
                                               own_review=False))


if __name__ == "__main__":
    unittest.main()
