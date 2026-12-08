#!/usr/bin/env python3
"""Concise read-only summarizer for boot-probe run reports (report.json).

Summarizes what a `tools/recomp/run_boot.py` run actually measured, without
re-running anything and without publishing game bytes:

  * status            per-run outcome exactly as classified by run_boot.py,
                      plus what that outcome does and does not prove
  * initial-save      *.d2s files present under the run sandbox (presence and
      presence        size only -- never parsed, never printed)
  * last blocker      the probe's first BLOCKER (or FAIL), else the guest exit
                      record plus the last failing import calls and adapter
                      stderr notes
  * input-step        script steps vs executed steps (INPUT/INPUT-STATS lines)
      completion
  * source drift      frozen-input integrity vs the report's provenance, and
                      the live worktree vs a frozen manifest.json (sha256 only)
  * screenshot paths  shot files and the final frame, by path and size only

Guarantees:

  * READ-ONLY: every file is opened for reading; the tool writes nothing.
  * No game bytes are published: assets, frames and screenshots are only
    hashed or stat'ed; save files are only stat'ed.
  * NEVER SUCCESS: no report field marks world entry, so the summary never
    claims one. In particular a guest `exit(0)` (status `guest-exit`, rc=0)
    is explicitly reported as NOT world success -- the measured wave12 LNG
    failure terminates with exactly that exit code. A watchdog `timeout` run
    is reported as an idle-loop stop, also not a game outcome.

Usage:

  python3 tools/summarize_boot_report.py build/w12-boot/frozen/build/create-world
  python3 tools/summarize_boot_report.py .../report.json --json
  python3 tools/summarize_boot_report.py <run-dir> --manifest build/w12-boot/manifest.json

Exit codes: 0 = summary produced, 2 = report missing or unreadable.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import sys
from pathlib import Path

# Bounds: summaries stay concise even for interrupted or bloated reports.
MAX_SAVES = 32
MAX_SHOTS = 64
MAX_FAILING_IMPORTS = 3
TAIL_BYTES = 65536          # how much of a paths log / stderr we read
MANIFEST_SEARCH_UP = 6      # how many parent dirs to search for manifest.json

FAILING_IMPORT_RX = re.compile(r"-> eax=[0-9a-fA-F]{8} err=[1-9a-fA-F]")
STDERR_NOTE_RX = re.compile(
    r"(?i)\b(messagebox|error|fail|halt|trapped|unable)\b")


def sha256_file(path: Path) -> str | None:
    """sha256 of a file, or None when it cannot be read. Read-only."""
    h = hashlib.sha256()
    try:
        with path.open("rb") as f:
            for chunk in iter(lambda: f.read(1 << 20), b""):
                h.update(chunk)
    except OSError:
        return None
    return h.hexdigest()


def display_path(path: Path | str, base: Path) -> str:
    """Path relative to base when it sits under it, else the absolute path."""
    p = Path(path)
    try:
        rel = p.resolve().relative_to(base.resolve())
        return str(rel)
    except (ValueError, OSError):
        return str(p)


# ------------------------------------------------------------- status ----

BLOCKER_KIND_MEANING = {
    "timeout": "probe watchdog stopped an idle run (progress, not a crash)",
    "cpu-trap": "guest trapped on an unimplemented/invalid CPU path",
    "memory-trap": "guest tripped a guest-memory guard",
    "signal": "probe stopped on an unexpected host signal",
}

# What each run_boot.py classification proves. None of them is world entry:
# no report field records world entry, so none may be inferred.
STATUS_MEANINGS = {
    "runner-timeout":
        "runner backstop killed the probe at the wall-clock timeout; "
        "no game outcome",
    "guest-exit":
        "guest called exit(); exit code 0 is NOT world success "
        "(the measured wave12 LNG failure exits 0)",
    "returned":
        "probe plan completed its own RESULT check; still not a "
        "world-entry claim",
    "setup-failed":
        "probe setup failed before the guest ran",
    "sanitizer-error":
        "sanitizer (ASan/LSan/UBSan) reported a defect",
    "build-failed":
        "probe build failed; the guest never ran",
    "preflight":
        "import preflight only; the guest never ran",
}


def status_meaning(status: str, rc: int | None,
                   blocker_kind: str | None) -> str:
    """One honest sentence per status. Never a success claim."""
    if status == "blocked":
        base = BLOCKER_KIND_MEANING.get(blocker_kind or "",
                                        "first blocker recorded by the probe")
        return f"blocked rc={rc}: {base}"
    if status == "guest-exit":
        return (f"guest called exit() with code {rc}; exit code 0 is NOT "
                "world success (the measured wave12 LNG failure exits 0)")
    for key, text in STATUS_MEANINGS.items():
        if status == key or status.startswith(key):
            return text
    if status.startswith(("rc-mismatch", "late-fault", "incomplete")):
        return f"{status}; outcome not established"
    return f"{status}; outcome not established"


# -------------------------------------------------------------- input ----

def parse_input_steps(lines: list[str]) -> dict:
    """steps_total / steps_executed / complete from INPUT* protocol lines."""
    out = {"script": None, "steps_total": None, "steps_executed": None,
           "complete": None, "last_step": None}
    seen_steps = 0
    stats = None
    script = None
    last = None
    for ln in lines:
        if ln.startswith("INPUT script="):
            # INPUT script=<path> steps=<N>
            parts = ln.split()
            script = ln[len("INPUT script="):].split(" steps=")[0]
            for p in parts[1:]:
                if p.startswith("steps="):
                    seen_steps = int(p[len("steps="):])
        elif ln.startswith("INPUT-STATS "):
            kv = dict(p.split("=", 1) for p in ln.split()[1:] if "=" in p)
            stats = (int(kv.get("steps", -1)), int(kv.get("executed", -1)))
        elif ln.startswith("INPUT "):
            # INPUT <n> line=<l> <command...> [presents=<p>]
            parts = ln.split()
            last = " ".join(parts[3:]) if len(parts) > 3 else ""
    if stats and stats[0] >= 0 and stats[1] >= 0:
        out["steps_total"], out["steps_executed"] = stats
    else:
        out["steps_total"] = seen_steps if seen_steps else None
        # executed is unknown without STATS; a mid-run kill loses the tally.
        out["steps_executed"] = None
    out["script"] = script
    if out["steps_total"] is not None and out["steps_executed"] is not None:
        out["complete"] = out["steps_executed"] >= out["steps_total"]
    out["last_step"] = last
    return out


# ------------------------------------------------- saves / shots / etc ----

def find_initial_saves(run: dict, report_dir: Path) -> list[dict]:
    """*.d2s files under the run sandbox: presence and size only."""
    sandbox = run.get("sandbox")
    if not sandbox:
        return []
    sandbox = Path(sandbox)
    if not sandbox.is_dir():
        sandbox = report_dir / sandbox
    if not sandbox.is_dir():
        return []
    saves = []
    for dirpath, _dirnames, filenames in os.walk(sandbox):
        for name in sorted(filenames):
            if name.lower().endswith(".d2s"):
                p = Path(dirpath) / name
                try:
                    saves.append({"path": display_path(p, report_dir),
                                  "size": p.stat().st_size})
                except OSError:
                    continue
                if len(saves) >= MAX_SAVES:
                    return saves
    return saves


def find_screenshots(run: dict, report_dir: Path) -> list[dict]:
    """Shot files + final frame: paths and sizes only, bytes never read."""
    found: dict[str, dict] = {}
    frame = run.get("frame")
    if frame:
        p = Path(frame)
        if p.is_file():
            found[str(p)] = {"path": display_path(p, report_dir),
                             "size": p.stat().st_size}
    shots_dir = run.get("shots")
    if shots_dir:
        d = Path(shots_dir)
        if d.is_dir():
            for p in sorted(d.iterdir()):
                if p.is_file():
                    found[str(p)] = {"path": display_path(p, report_dir),
                                     "size": p.stat().st_size}
        # interrupted runs: fall back to the INPUT-SHOT protocol names
        if not d.is_dir():
            for ln in (run.get("parsed") or {}).get("shots", []):
                name = ln.split()[0] if ln.split() else None
                if name:
                    p = d / name
                    if p.is_file():
                        found[str(p)] = {
                            "path": display_path(p, report_dir),
                            "size": p.stat().st_size}
    shots = sorted(found.values(), key=lambda s: s["path"])
    return shots[:MAX_SHOTS]


def tail_lines(path: Path, max_bytes: int = TAIL_BYTES) -> list[str]:
    """Last non-empty lines of a text log, reading at most max_bytes."""
    try:
        size = path.stat().st_size
        with path.open("rb") as f:
            if size > max_bytes:
                f.seek(size - max_bytes)
            data = f.read(max_bytes)
    except OSError:
        return []
    lines = [ln.decode("utf-8", "replace").rstrip()
             for ln in data.splitlines()]
    return [ln for ln in lines if ln.strip()]


def stderr_notes(run: dict, cap: int) -> list[str]:
    """Bounded adapter diagnostic lines from the run's stderr log. The LAST
    lines are kept: they are the ones closest to the outcome."""
    err_path = run.get("stderr_path")
    if not err_path:
        return []
    notes = [ln for ln in tail_lines(Path(err_path))
             if STDERR_NOTE_RX.search(ln)]
    return notes[-cap:] if cap > 0 else []


def failing_imports(run: dict, cap: int) -> list[str]:
    """Last paths-log calls that logged a nonzero err=. Note: this includes
    benign misses (registry probing) and stale last-error values on success
    (e.g. RegCloseKey); the lines are facts, not adjudicated failures."""
    paths_log = run.get("paths_log")
    if not paths_log:
        return []
    hits = [ln for ln in tail_lines(Path(paths_log))
            if FAILING_IMPORT_RX.search(ln)]
    return hits[-cap:]


def extract_blocker(run: dict, report_dir: Path, note_cap: int) -> dict:
    """The last blocker, by decreasing authority:

      1. the probe's first BLOCKER line (kind/pc/import, rc-checked upstream)
      2. a probe FAIL line (setup failure)
      3. the guest exit record, plus the last failing import calls from the
         paths log and bounded adapter stderr notes
      4. nothing recorded
    """
    parsed = run.get("parsed") or {}
    b = parsed.get("blocker")
    if b:
        return {"source": "probe BLOCKER", "kind": b.get("kind"),
                "pc": b.get("pc"), "import": b.get("import"),
                "line": b.get("line"), "exit": None,
                "last_err_lines": [], "stderr_notes": []}
    fail = parsed.get("fail")
    if fail:
        return {"source": "probe FAIL", "kind": None, "pc": None,
                "import": None, "line": fail, "exit": None,
                "last_err_lines": [], "stderr_notes": []}
    exit_rec = parsed.get("exit")
    if exit_rec:
        return {"source": "guest exit", "kind": None, "pc": None,
                "import": None, "line": None, "exit": exit_rec.get("line"),
                "last_err_lines": failing_imports(run, MAX_FAILING_IMPORTS),
                "stderr_notes": stderr_notes(run, note_cap)}
    return {"source": "none", "kind": None, "pc": None, "import": None,
            "line": None, "exit": None,
            "last_err_lines": failing_imports(run, MAX_FAILING_IMPORTS),
            "stderr_notes": stderr_notes(run, note_cap)}


# --------------------------------------------------------------- drift ----

def check_frozen_inputs(report: dict, report_dir: Path) -> dict:
    """Re-hash the frozen inputs recorded in the report's provenance.
    Problems are reported by package-relative frozen path (the copy inside
    the run directory), which is stable across machines."""
    prov = report.get("provenance") or {}
    files = prov.get("files") or []
    drifted, missing = [], []
    for entry in files:
        frozen_rel = entry.get("frozen")
        if not frozen_rel:
            continue
        p = report_dir / frozen_rel
        if not p.is_file():
            missing.append(frozen_rel)
            continue
        if sha256_file(p) != entry.get("sha256"):
            drifted.append(frozen_rel)
    return {"checked": len(files), "drifted": drifted, "missing": missing}


def load_manifest(report_dir: Path, explicit: str | None,
                  disabled: bool) -> dict | None:
    """Find a frozen manifest.json: explicit path, else walk up from the
    report directory. Accepts a JSON list of {path, sha256} entries."""
    if disabled:
        return None
    candidates = [Path(explicit)] if explicit else []
    if not explicit:
        d = report_dir
        for _ in range(MANIFEST_SEARCH_UP):
            candidates.append(d / "manifest.json")
            if d.parent == d:
                break
            d = d.parent
    for cand in candidates:
        try:
            data = json.loads(cand.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            continue
        if (isinstance(data, list) and data
                and all(isinstance(e, dict)
                        and isinstance(e.get("path"), str)
                        and isinstance(e.get("sha256"), str)
                        for e in data)):
            return {"path": str(cand), "entries": data}
    return None


def check_live_tree(manifest: dict, root: Path) -> dict:
    """Live worktree vs frozen manifest: sha256 mismatch or missing file."""
    changed, missing = [], []
    for entry in manifest["entries"]:
        p = root / entry["path"]
        if not p.is_file():
            missing.append(entry["path"])
            continue
        if sha256_file(p) != entry["sha256"]:
            changed.append(entry["path"])
    return {"manifest": manifest["path"], "checked": len(manifest["entries"]),
            "changed": changed, "missing": missing}


# ------------------------------------------------------------ summary ----

def summarize_run(run: dict, report_dir: Path,
                  note_cap: int) -> dict:
    status = run.get("status")
    rc = run.get("rc")
    parsed = run.get("parsed") or {}
    blocker = parsed.get("blocker") or {}
    blocker_kind = blocker.get("kind") if isinstance(blocker, dict) else None
    input_steps = parse_input_steps(parsed.get("input") or [])
    stats = parsed.get("stats") or {}
    return {
        "plan": run.get("plan"),
        "status": status,
        "rc": rc,
        "timed_out": run.get("timed_out"),
        "timeout_s": run.get("timeout_s"),
        "status_meaning": status_meaning(status, rc, blocker_kind),
        # No report field marks world entry. It must never be inferred from
        # an exit code -- rc=0 guest exits are the documented failure mode.
        "world_success": False,
        "world_entry_evidence": "none recorded in report",
        "exit_code_note": run.get("exit_code_note"),
        "progress_stage": (report_stage(run)),
        "input": input_steps,
        "initial_saves": find_initial_saves(run, report_dir),
        "blocker": extract_blocker(run, report_dir, note_cap),
        "screenshots": find_screenshots(run, report_dir),
        "stats": {k: stats.get(k) for k in
                  ("import_calls", "shim_calls", "unresolved")
                  if stats.get(k) is not None},
    }


def report_stage(run: dict) -> dict | None:
    ann = run.get("annotation") or {}
    stage = ann.get("progress_lower_bound")
    if isinstance(stage, dict):
        return {"stage": stage.get("stage"), "order": stage.get("order"),
                "name": stage.get("name")}
    return None


def summarize(report: dict, report_path: Path, root: Path,
              manifest_override: str | None, no_manifest: bool,
              note_cap: int, drift: bool = True) -> dict:
    report_dir = report_path.parent
    runs = [summarize_run(r, report_dir, note_cap)
            for r in (report.get("runs") or [])
            if isinstance(r, dict)]
    build = report.get("build") or {}
    first_blocker = report.get("first_blocker") or {}
    out = {
        "report": display_path(report_path, root),
        "status": report.get("status"),
        "first_blocker": first_blocker if first_blocker else None,
        "world_success": False,
        "world_entry_evidence": "none recorded in report",
        "build": {"ok": build.get("ok"),
                  "warnings": len(build.get("warnings") or [])},
        "provenance": {
            "stable": (report.get("provenance") or {}).get("stable"),
            "complete": (report.get("provenance") or {}).get("complete"),
        },
        "runs": runs,
    }
    if drift:
        frozen = check_frozen_inputs(report, report_dir)
        manifest = load_manifest(report_dir, manifest_override, no_manifest)
        live = check_live_tree(manifest, root) if manifest else None
        out["drift"] = {"frozen_inputs": frozen, "live_manifest": live}
    return out


# -------------------------------------------------------------- render ----

def fmt_bytes(n: int) -> str:
    return f"{n} B"


def render_text(s: dict, max_drift: int) -> str:
    L = []
    L.append(f"report:   {s['report']}")
    L.append(f"status:   {s['status']}")
    L.append(f"world:    world_success={s['world_success']} "
             f"({s['world_entry_evidence']})")
    b = s.get("build") or {}
    L.append(f"build:    ok={b.get('ok')} warnings={b.get('warnings')}")
    for r in s["runs"]:
        L.append(f"run {r['plan'] or '?'}: status={r['status']} rc={r['rc']} "
                 f"timed_out={r['timed_out']} (timeout {r['timeout_s']}s)")
        L.append(f"  meaning:  {r['status_meaning']}")
        st = r.get("progress_stage")
        if st:
            L.append(f"  progress: stage {st['stage']} (#{st['order']}) "
                     f"{(st['name'] or '')[:100]}")
        i = r["input"]
        if i["steps_total"] is not None:
            comp = ("complete" if i["complete"]
                    else "INCOMPLETE" if i["steps_executed"] is not None
                    else "executed tally unavailable (interrupted run)")
            L.append(f"  input:    {i['steps_executed']}/{i['steps_total']} "
                     f"steps ({comp}); last: {i['last_step']}")
        else:
            L.append("  input:    no input script recorded")
        saves = r["initial_saves"]
        if saves:
            items = ", ".join(f"{sv['path']} ({fmt_bytes(sv['size'])})"
                              for sv in saves)
            L.append(f"  saves:    {len(saves)} initial save(s): {items}")
        else:
            L.append("  saves:    no initial save present")
        bl = r["blocker"]
        if bl["source"] == "probe BLOCKER":
            L.append(f"  blocker:  kind={bl['kind']} import={bl['import']} "
                     f"pc={bl['pc']}")
            L.append(f"            {bl['line']}")
        elif bl["source"] == "probe FAIL":
            L.append(f"  blocker:  probe FAIL: {bl['line']}")
        elif bl["source"] == "guest exit":
            L.append(f"  blocker:  guest exit: {bl['exit']}")
            for ln in bl["last_err_lines"]:
                L.append(f"            err line: {ln[:140]}")
            for ln in bl["stderr_notes"]:
                L.append(f"            stderr: {ln[:140]}")
        else:
            L.append("  blocker:  none recorded")
        shots = r["screenshots"]
        if shots:
            names = ", ".join(sh["path"] for sh in shots[:6])
            more = f" (+{len(shots) - 6} more)" if len(shots) > 6 else ""
            L.append(f"  shots:    {len(shots)} file(s): {names}{more}")
        else:
            L.append("  shots:    none found")
        if r["stats"]:
            kv = ", ".join(f"{k} {v}" for k, v in r["stats"].items())
            L.append(f"  stats:    {kv}")
    d = s.get("drift")
    if d:
        f = d["frozen_inputs"]
        extra = (f", {len(f['missing'])} missing" if f["missing"] else "")
        L.append(f"drift:    frozen inputs {len(f['drifted'])} drifted / "
                 f"{f['checked']} checked{extra}")
        for p in f["drifted"][:max_drift]:
            L.append(f"          frozen drifted: {p}")
        lm = d.get("live_manifest")
        if lm:
            L.append(f"drift:    live vs {lm['manifest']}: "
                     f"{len(lm['changed'])} changed, "
                     f"{len(lm['missing'])} missing / "
                     f"{lm['checked']} checked")
            for p in lm["changed"][:max_drift]:
                L.append(f"          live changed: {p}")
            for p in lm["missing"][:max_drift]:
                L.append(f"          live missing: {p}")
    return "\n".join(L)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description="Read-only summary of a boot-probe report.json "
                    "(never claims world success).")
    ap.add_argument("report", help="report.json or the run directory holding it")
    ap.add_argument("--json", action="store_true", dest="as_json",
                    help="machine-readable output")
    ap.add_argument("--root", default=".", type=Path,
                    help="worktree root for manifest-relative paths "
                         "(default: cwd)")
    ap.add_argument("--manifest", default=None,
                    help="frozen manifest.json (default: discover by "
                         "walking up from the report)")
    ap.add_argument("--no-manifest", action="store_true",
                    help="skip live-tree manifest comparison")
    ap.add_argument("--no-drift", action="store_true",
                    help="skip all drift checking (hashing)")
    ap.add_argument("--max-drift", type=int, default=20,
                    help="drift items shown in text output (default 20)")
    ap.add_argument("--max-notes", type=int, default=3,
                    help="stderr note lines per run (default 3)")
    a = ap.parse_args(argv)

    report_path = Path(a.report)
    if report_path.is_dir():
        report_path = report_path / "report.json"
    if not report_path.is_file():
        print(f"summarize_boot_report: report not found: {report_path}",
              file=sys.stderr)
        return 2
    try:
        report = json.loads(report_path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        print(f"summarize_boot_report: cannot read report: {e}",
              file=sys.stderr)
        return 2
    if not isinstance(report, dict):
        print("summarize_boot_report: report is not a JSON object",
              file=sys.stderr)
        return 2

    s = summarize(report, report_path, a.root.resolve(), a.manifest,
                  a.no_manifest, a.max_notes, drift=not a.no_drift)
    if a.as_json:
        print(json.dumps(s, indent=1))
    else:
        print(render_text(s, a.max_drift))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
