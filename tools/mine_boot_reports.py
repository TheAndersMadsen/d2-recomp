#!/usr/bin/env python3
"""Read-only miner for frozen boot-probe evidence (report.json trees).

Walks an evidence root (default ``build/``), classifies every ``report.json``
written by ``tools/recomp/run_boot.py`` (schema per
``tools/summarize_boot_report.py``), and aggregates across all surviving
frozen runs:

  * inventory      one record per evidence report: tree, wave label,
                   mtime date, outcome bucket, progress depth, blocker kinds
  * adapter debt   imports the preflight left unbound (state != "shim") or
                   rejected, by name -> reports/waves seen
  * trap sites     probe BLOCKER records (kind + pc/import) and guest
                   exit() sites, clustered by site
  * stall points   import names in the probe's last-calls ring for runs that
                   did not return (the ring is the tail of the run, not a
                   profile)
  * depth trends   per-wave progress lower bound over file mtime order

Guarantees, mirroring tools/summarize_boot_report.py:

  * READ-ONLY over the evidence root: every evidence file is opened for
    reading only; the tool writes nothing outside ``--out`` (which must be
    its own directory; default ``build/glm2-boot-mining/``).
  * No game bytes are published: names, addresses, counts, dates only.
  * NEVER SUCCESS: no report field marks world entry, so none is inferred.
    A guest ``exit(0)`` and a watchdog timeout are not world success, and
    the aggregate says so.
  * Honest sampling: frequencies come only from surviving frozen reports --
    a biased sample of the runs anyone chose to keep. Reports under
    ``*test*``/``selftest``/``fixture``/``synthetic`` path segments are
    runner self-test evidence and are excluded unless ``--include-tests``.

Usage:

  python3 tools/mine_boot_reports.py                    # sweep + top table
  python3 tools/mine_boot_reports.py --root build --top 10
  python3 tools/mine_boot_reports.py --json PATH --md PATH
  python3 tools/mine_boot_reports.py --out build/glm2-boot-mining --quiet

Exit codes: 0 = aggregate produced, 2 = evidence root missing.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys
from collections import Counter, defaultdict
from datetime import datetime, timezone
from pathlib import Path

# Path segments that mark runner self-test evidence, not real boot runs.
TEST_SEGMENT_RX = re.compile(r"(?i)(^|[^a-z])(test|selftest|fixture|synthetic)([^a-z]|$)")

# Coarse outcome buckets. None of them is world success.
OUTCOME_OF_STATUS = {
    "returned": "returned",
    "guest-exit": "guest-exit",
    "runner-timeout": "timeout",
    "blocked": "blocked",
}

TAIL_RING = 64  # probe's fixed last-calls ring size (informational only)


def wave_label(tree: str) -> str:
    """Heuristic wave label for a build/ top-level evidence tree."""
    m = re.match(r"^w(\d+)[-_.]", tree)
    if m:
        return f"w{m.group(1)}"
    m = re.match(r"^(claude|opus|glm|astra)-wave(\d+)", tree)
    if m:
        return f"{m.group(1)}-wave{m.group(2)}"
    m = re.match(r"^(opus|astra)-fleet-wave(\d+)", tree)
    if m:
        return f"{m.group(1)}-wave{m.group(2)}"
    return tree


def outcome_bucket(run: dict) -> str:
    status = run.get("status")
    if status == "blocked":
        b = (run.get("parsed") or {}).get("blocker") or {}
        kind = b.get("kind") if isinstance(b, dict) else None
        if kind == "timeout":
            return "timeout"
        if kind in ("cpu-trap", "memory-trap", "signal"):
            return "trap"
        return "blocked"
    return OUTCOME_OF_STATUS.get(status, "unestablished")


def mtime_date(path: Path) -> str:
    """Evidence file mtime as a UTC date. This is file metadata, not a
    recorded run-start timestamp: treat it as an ordering hint only."""
    try:
        st = path.stat()
    except OSError:
        return "unknown"
    return datetime.fromtimestamp(st.st_mtime, tz=timezone.utc).strftime("%Y-%m-%d")


def parse_blocker_site(run: dict) -> dict | None:
    """The run's first blocker as a clusterable site, when it names one."""
    b = (run.get("parsed") or {}).get("blocker")
    if not isinstance(b, dict) or not b.get("kind"):
        return None
    pc = b.get("pc") or None
    imp = b.get("import") or None
    what = None
    line = b.get("line") or ""
    m = re.search(r"what=(.*)$", line)
    if m:
        what = m.group(1).strip()
    if not (pc or imp or what):
        return None
    return {"kind": b.get("kind"), "pc": pc, "import": imp, "what": what}


def depth_of_run(run: dict) -> dict | None:
    ann = run.get("annotation") or {}
    stage = ann.get("progress_lower_bound")
    if isinstance(stage, dict) and stage.get("stage") is not None:
        return {"stage": stage.get("stage"),
                "order": stage.get("order"),
                "name": (stage.get("name") or "")[:120]}
    return None


def lane_hint(import_name: str) -> str:
    """Owner-lane hint by DLL prefix (run_boot.py's lane list). A KERNEL32
    import's sublane (memory/files/sync/...) is not derivable from the
    report alone, so the hint stops at the DLL."""
    dll = import_name.split("!", 1)[0].upper()
    return {
        "KERNEL32": "kernel32 (sublane by function)",
        "ADVAPI32": "advapi",
        "USER32": "user32",
        "GDI32": "gdi32",
        "WS2_32": "socket/winsock lane",
        "DSOUND": "audio_stub",
        "WINMM": "audio_stub/winmm",
    }.get(dll, "no dedicated lane")


# ----------------------------------------------------------- discovery ----

def iter_report_files(root: Path):
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames.sort()
        if "report.json" in filenames:
            yield Path(dirpath) / "report.json"


def classify_report(path: Path, root: Path):
    """(record-or-None, category) for one candidate report file.

    category: boot | selftest | unreadable | not-boot.
    """
    try:
        report = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError, RecursionError):
        return None, "unreadable"
    if not isinstance(report, dict):
        return None, "not-boot"
    runs = report.get("runs")
    if not isinstance(runs, list) or not runs \
            or not all(isinstance(r, dict) for r in runs):
        return None, "not-boot"
    rel = path.relative_to(root)
    is_test = any(TEST_SEGMENT_RX.search(part) for part in rel.parts[:-1])
    return report, "selftest" if is_test else "boot"


def mine_run(run: dict) -> dict:
    """Per-run evidence extraction. Reads only report.json content."""
    parsed = run.get("parsed") or {}
    imports = parsed.get("imports") or {}
    unbound = {name: (v or {}).get("state") or "unknown"
               for name, v in imports.items()
               if isinstance(v, dict) and v.get("state") != "shim"}
    counts = parsed.get("counts") or {}
    tail = [rec.get("import") for rec in (parsed.get("last") or [])
            if isinstance(rec, dict) and rec.get("import")]
    exit_rec = parsed.get("exit") or {}
    return {
        "plan": run.get("plan"),
        "status": run.get("status"),
        "rc": run.get("rc"),
        "outcome": outcome_bucket(run),
        "depth": depth_of_run(run),
        "blocker_site": parse_blocker_site(run),
        "exit_site": exit_rec.get("in") if isinstance(exit_rec, dict) else None,
        "unbound": unbound,
        "counts": counts if isinstance(counts, dict) else {},
        "tail": tail,
        "stats": {k: parsed.get("stats", {}).get(k)
                  for k in ("import_calls", "shim_calls", "unresolved")
                  if isinstance(parsed.get("stats"), dict)
                  and parsed.get("stats", {}).get(k) is not None},
    }


def blocker_of_first(report: dict) -> dict | None:
    """Report-level fallback: run_boot.py keeps the first BLOCKER both in the
    run's parsed lines and under `first_blocker`; some reports only have the
    latter (e.g. the retained wave-5 canonical measurement)."""
    fb = report.get("first_blocker")
    if not isinstance(fb, dict):
        return None
    b = fb.get("blocker")
    if not isinstance(b, dict):
        return None
    pc = b.get("pc") or None
    imp = b.get("import") or None
    what = None
    line = b.get("line") or ""
    m = re.search(r"what=(.*)$", line)
    if m:
        what = m.group(1).strip()
    if not (b.get("kind") and (pc or imp or what)):
        return None
    return {"kind": b.get("kind"), "pc": pc, "import": imp, "what": what,
            "plan": fb.get("plan")}


def mine_report(path: Path, root: Path, report: dict) -> dict:
    runs = [mine_run(r) for r in report["runs"]]
    depths = [r["depth"] for r in runs if r["depth"]]
    top_depth = max(depths, key=lambda d: (d["order"] if d["order"]
                                           is not None else -1)) if depths else None
    blockers = [dict(r["blocker_site"], plan=r["plan"])
                for r in runs if r["blocker_site"]]
    if not blockers:
        fb = blocker_of_first(report)  # retained-first-blocker fallback
        if fb:
            blockers = [fb]
    first = report.get("first_blocker") or {}
    statuses = [r["status"] for r in runs]
    return {
        "path": str(path.relative_to(root)),
        "tree": path.relative_to(root).parts[0],
        "wave": wave_label(path.relative_to(root).parts[0]),
        "date": mtime_date(path),
        "status": report.get("status"),
        "statuses": statuses,
        "outcomes": sorted({r["outcome"] for r in runs}),
        "plans": sorted({str(r["plan"]) for r in runs}),
        "depth": top_depth,
        "blocker_sites": blockers,
        "first_blocker_status": first.get("status") if isinstance(first, dict) else None,
        "lanes_linked": sorted({l.get("lane") for l in (report.get("lanes") or [])
                                if isinstance(l, dict) and l.get("status") == "linked"}),
        "runs": runs,
    }


# ---------------------------------------------------------- aggregation ----

def aggregate(records: list[dict]) -> dict:
    waves = Counter(r["wave"] for r in records)
    outcomes = Counter(o for r in records for o in r["outcomes"])

    # Static adapter-debt surface: unbound/rejected imports per report.
    unbound_reports = defaultdict(list)   # import -> [record keys]
    for r in records:
        names = set()
        for run in r["runs"]:
            names.update(run["unbound"])
        for name in names:
            unbound_reports[name].append(r)

    # Trap sites: probe BLOCKERs with a named site. A site clusters by
    # (kind, pc) when the trap has a pc, else by the named import; imports
    # named in any blocker are indexed separately for the debt score.
    trap_clusters = defaultdict(lambda: {"reports": [], "waves": set(),
                                         "plans": set(), "what": Counter()})
    trap_imports = defaultdict(set)  # import name -> report paths
    for r in records:
        for b in r["blocker_sites"]:
            key = (b["kind"], b.get("pc") or f"import={b.get('import')}")
            c = trap_clusters[key]
            c["reports"].append(r["path"])
            c["waves"].add(r["wave"])
            plan = b.get("plan")
            if plan is not None:
                c["plans"].add(str(plan))
            else:
                for p in r["plans"]:
                    c["plans"].add(p)
            if b.get("what"):
                c["what"][b["what"]] += 1
            if b.get("import"):
                trap_imports[b["import"]].add(r["path"])

    # Guest exit sites (exit() called from inside an import call).
    exit_sites = defaultdict(lambda: {"count": 0, "waves": set(), "rc": Counter()})
    for r in records:
        for run in r["runs"]:
            if run["exit_site"]:
                e = exit_sites[run["exit_site"]]
                e["count"] += 1
                e["waves"].add(r["wave"])
                e["rc"][run["rc"]] += 1

    # Stall points: last-calls ring of runs that did not return.
    stall = defaultdict(lambda: {"runs": 0, "waves": set(), "ring": 0})
    for r in records:
        for run in r["runs"]:
            if run["outcome"] in ("returned",):
                continue
            names = sorted(set(run["tail"]))
            for name in names:
                s = stall[name]
                s["runs"] += 1
                s["waves"].add(r["wave"])
                s["ring"] += run["tail"].count(name)

    # Debt rows: one per unbound/rejected import, ordered by how many
    # waves/reports carry it, then by reached-evidence. The score is a
    # tie-breaker only; the columns are the honest quantities.
    debt_rows = []
    for name, reps in unbound_reports.items():
        s = stall.get(name) or {"runs": 0, "waves": set()}
        traps = len(trap_imports.get(name, ()))
        states = Counter()
        for r in reps:
            for run in r["runs"]:
                if name in run["unbound"]:
                    states[run["unbound"][name]] += 1
        debt_rows.append({
            "import": name,
            "lane_hint": lane_hint(name),
            "states": dict(states),
            "unbound_reports": len(reps),
            "unbound_waves": sorted({r["wave"] for r in reps}),
            "stall_runs": s["runs"],
            "stall_waves": sorted(s["waves"]),
            "trap_reports": traps,
            "score": 3 * s["runs"] + 3 * traps + len(reps),
        })
    debt_rows.sort(key=lambda d: (-len(d["unbound_waves"]),
                                  -d["unbound_reports"],
                                  -(d["stall_runs"] + 3 * d["trap_reports"]),
                                  d["import"]))

    # Depth trends: per wave, the max progress lower bound over time.
    by_wave = defaultdict(list)
    for r in records:
        if r["depth"]:
            by_wave[r["wave"]].append(r)
    trends = []
    for wave, rs in by_wave.items():
        rs_sorted = sorted(rs, key=lambda r: r["date"])
        orders = [r["depth"]["order"] for r in rs if r["depth"]["order"] is not None]
        best = max(orders) if orders else None
        stages = Counter(r["depth"]["stage"] for r in rs)
        trends.append({
            "wave": wave,
            "dates": [rs_sorted[0]["date"], rs_sorted[-1]["date"]],
            "reports_with_depth": len(rs),
            "max_stage_order": best,
            "top_stage": stages.most_common(1)[0][0],
            "statuses": dict(Counter(s for r in rs for s in r["statuses"])),
        })
    trends.sort(key=lambda t: (t["dates"][0], t["wave"]))

    return {
        "generated": datetime.now(tz=timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "root_note": "frequencies come only from surviving frozen reports "
                     "(a biased sample); absence of evidence is not absence "
                     "of debt",
        "world_success": False,
        "totals": {
            "reports": len(records),
            "runs": sum(len(r["runs"]) for r in records),
            "waves": len(waves),
            "trees": len({r["tree"] for r in records}),
            "outcomes": dict(outcomes),
        },
        "waves": {w: {"reports": c} for w, c in sorted(waves.items())},
        "debt_rows": debt_rows,
        "trap_sites": [
            {"kind": k[0], "site": k[1],
             "reports": len(c["reports"]), "waves": sorted(c["waves"]),
             "plans": sorted(c["plans"]),
             "what": dict(c["what"].most_common(2))}
            for k, c in sorted(trap_clusters.items(),
                               key=lambda kv: -len(kv[1]["reports"]))],
        "exit_sites": [
            {"site": site, "count": c["count"], "waves": sorted(c["waves"]),
             "rc": {str(k): v for k, v in sorted(c["rc"].items())}}
            for site, c in sorted(exit_sites.items(),
                                  key=lambda kv: -kv[1]["count"])],
        "stall_hotspots": [
            {"import": name, "runs": c["runs"], "ring_hits": c["ring"],
             "waves": sorted(c["waves"]), "lane_hint": lane_hint(name)}
            for name, c in sorted(stall.items(),
                                  key=lambda kv: (-kv[1]["runs"], kv[0]))],
        "depth_trends": trends,
        "inventory": [
            {k: r[k] for k in ("path", "tree", "wave", "date", "status",
                               "outcomes", "plans", "depth")}
            for r in sorted(records, key=lambda r: (r["date"], r["path"]))],
    }


# -------------------------------------------------------------- render ----

def render_md(a: dict, top: int) -> str:
    L = []
    t = a["totals"]
    L.append("# Boot evidence mining — frozen report sweep")
    L.append("")
    L.append(f"Generated {a['generated']} (read-only sweep; never boots).")
    L.append(f"Evidence: {t['reports']} reports, {t['runs']} runs, "
             f"{t['waves']} waves, {t['trees']} trees. Outcomes: "
             + ", ".join(f"{k}={v}" for k, v in sorted(t["outcomes"].items()))
             + ".")
    L.append("")
    L.append(f"> {a['root_note']}. `world_success=False` always: no report "
             "field marks world entry; a guest exit(0) and a watchdog "
             "timeout are not world success.")
    L.append("")
    L.append(f"## Top adapter debt (top {top} of {len(a['debt_rows'])} "
             "unbound/rejected imports)")
    L.append("")
    L.append("| # | import | states | unbound rpt/waves | stall runs | trap reports | lane hint |")
    L.append("|---|---|---|---|---|---|---|")
    for i, d in enumerate(a["debt_rows"][:top], 1):
        states = ",".join(f"{k}:{v}" for k, v in sorted(d["states"].items()))
        L.append(f"| {i} | `{d['import']}` | {states or '-'} | "
                 f"{d['unbound_reports']}/{len(d['unbound_waves'])} | "
                 f"{d['stall_runs']} | {d['trap_reports']} | {d['lane_hint']} |")
    L.append("")
    L.append("## Trap sites (probe BLOCKER clusters)")
    L.append("")
    L.append("| kind | site | reports | waves | plans |")
    L.append("|---|---|---|---|---|")
    for c in a["trap_sites"][:top]:
        L.append(f"| {c['kind']} | `{c['site']}` | {c['reports']} | "
                 f"{','.join(c['waves'])} | {','.join(c['plans'])} |")
    L.append("")
    L.append("## Stall hotspots (import names in the last-calls ring of "
             "non-returned runs)")
    L.append("")
    L.append("| import | runs | ring hits | waves | lane hint |")
    L.append("|---|---|---|---|---|")
    for s in a["stall_hotspots"][:top]:
        L.append(f"| `{s['import']}` | {s['runs']} | {s['ring_hits']} | "
                 f"{','.join(s['waves'])} | {s['lane_hint']} |")
    L.append("")
    L.append("## Guest exit sites")
    L.append("")
    if a["exit_sites"]:
        L.append("| exit in | count | waves | rc |")
        L.append("|---|---|---|---|")
        for e in a["exit_sites"][:top]:
            rc = ",".join(f"rc{k}:{v}" for k, v in sorted(e["rc"].items()))
            L.append(f"| `{e['site']}` | {e['count']} | "
                     f"{','.join(e['waves'])} | {rc} |")
    else:
        L.append("none recorded")
    L.append("")
    L.append("## Depth trends (progress lower bound per wave, mtime order)")
    L.append("")
    L.append("| wave | dates | reports w/ depth | max stage order | top stage |")
    L.append("|---|---|---|---|---|")
    for tr in a["depth_trends"]:
        L.append(f"| {tr['wave']} | {tr['dates'][0]}..{tr['dates'][1]} | "
                 f"{tr['reports_with_depth']} | {tr['max_stage_order']} | "
                 f"{tr['top_stage']} |")
    L.append("")
    L.append("Depth is run_boot.py's progress *lower bound* (latest stage "
             "whose first-reached import the guest actually called); plans "
             "and input scripts differ across runs, and file mtimes are not "
             "recorded run-start timestamps, so trends are hints, not "
             "measurements.")
    return "\n".join(L) + "\n"


def render_text(a: dict, top: int) -> str:
    lines = ["top adapter debt (biased sample; see --md for full tables):"]
    hdr = (f"{'#':>3}  {'import':<40} {'unbound':>7} {'waves':>5} "
           f"{'stall':>5} {'traps':>5}  lane hint")
    lines.append(hdr)
    for i, d in enumerate(a["debt_rows"][:top], 1):
        lines.append(f"{i:>3}  {d['import']:<40} {d['unbound_reports']:>7} "
                     f"{len(d['unbound_waves']):>5} {d['stall_runs']:>5} "
                     f"{d['trap_reports']:>5}  {d['lane_hint']}")
    if not a["debt_rows"]:
        lines.append("  (no unbound/rejected import surface found)")
    t = a["totals"]
    lines.append(f"evidence: {t['reports']} reports / {t['runs']} runs / "
                 f"{t['waves']} waves; outcomes "
                 + ", ".join(f"{k}={v}" for k, v in sorted(t["outcomes"].items())))
    return "\n".join(lines)


# ----------------------------------------------------------------- main ----

def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description="Read-only aggregate over frozen boot-probe report.json "
                    "trees (never boots, never claims world success).")
    ap.add_argument("--root", type=Path, default=Path("build"),
                    help="evidence root to walk (default: build/)")
    ap.add_argument("--out", type=Path, default=Path("build/glm2-boot-mining"),
                    help="output directory (default: build/glm2-boot-mining)")
    ap.add_argument("--json", dest="json_path", default=None,
                    help="aggregate JSON path (default <out>/boot_mining.json)")
    ap.add_argument("--md", dest="md_path", default=None,
                    help="markdown report path (default <out>/boot_mining.md)")
    ap.add_argument("--top", type=int, default=10,
                    help="rows in the printed/written debt table (default 10)")
    ap.add_argument("--include-tests", action="store_true",
                    help="also mine runner self-test reports (default: skip)")
    ap.add_argument("--quiet", action="store_true", help="print nothing")
    a = ap.parse_args(argv)

    root = a.root
    if not root.is_dir():
        print(f"mine_boot_reports: evidence root not found: {root}",
              file=sys.stderr)
        return 2

    records, counts = [], Counter()
    for path in iter_report_files(root):
        report, cat = classify_report(path, root)
        counts[cat] += 1
        if cat == "boot" or (cat == "selftest" and a.include_tests):
            records.append(mine_report(path, root, report))
    if not records:
        print("mine_boot_reports: no boot evidence found (nothing fails "
              "here — an empty evidence tree is a valid result)",
              file=sys.stderr)
        # Still write the honest empty aggregate where requested.
    agg = aggregate(records)

    out = a.out
    json_path = Path(a.json_path) if a.json_path else out / "boot_mining.json"
    md_path = Path(a.md_path) if a.md_path else out / "boot_mining.md"
    json_path.parent.mkdir(parents=True, exist_ok=True)
    md_path.parent.mkdir(parents=True, exist_ok=True)
    json_path.write_text(json.dumps(agg, indent=1), encoding="utf-8")
    md_path.write_text(render_md(agg, a.top), encoding="utf-8")

    if not a.quiet:
        print(render_text(agg, a.top))
        print(f"json: {json_path}")
        print(f"md:   {md_path}")
        print(f"classification: boot={counts['boot']} "
              f"selftest-skipped={counts['selftest']} "
              f"not-boot={counts['not-boot']} "
              f"unreadable={counts['unreadable']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
