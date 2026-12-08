#!/usr/bin/env python3
"""Resumable dirs=16 dual-decoder verification with fail-closed provenance.

Only schema-2 evidence with an exact source manifest and full input hashes
can resume or seed. Pre-repair states (including promoted legacy hashes) are
historical only. Inputs are copied into private worker snapshots before decode.
The verification budget includes compilation, stops worker process groups, and
excludes population rehashing/report I/O. No visual/gameplay claim is implied.
"""
from __future__ import annotations

import math
import multiprocessing
from multiprocessing.connection import wait
import signal
import uuid
import hashlib
import json
import os
import re
import shutil
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests" / "glm_wave2"))

import dcc_dirs16_test as lane  # noqa: E402  (machinery + census parse)

HERE = ROOT / "build" / "w47-dcc16-provenance"
STATE = HERE / "state.json"
REPORT = HERE / "report.json"
PROGRESS_EVERY = 250
KEEP_RUNS = 2
DEFAULT_BUDGET_S = 120
EVIDENCE_SCHEMA = 2
DEFAULT_PROBE = 12
DIRS16_RE = re.compile(r"dirs=(\d+)")

# Sources a verdict depends on: the C helper links dcc.c + d2pal.c +
# address_space.c; the Python oracle is celview.py; the comparison
# protocol lives in the two wave2 modules and this driver.
DECODER_SOURCES = (
    ROOT / "runtime" / "src" / "dcc.c",
    ROOT / "runtime" / "src" / "d2pal.c",
    ROOT / "runtime" / "src" / "address_space.c",
    ROOT / "tools" / "celview.py",
    ROOT / "tests" / "glm_wave2" / "dcc_spotcheck_test.py",
    ROOT / "tests" / "glm_wave2" / "dcc_dirs16_test.py",
    ROOT / "tools/mpq.py",
    ROOT / "tools/asset_sweep_full.py",
    ROOT / "tools/asset_census.py",
    ROOT / "tests/glm_wave2/asset_census_harness.c",
    ROOT / "runtime/src/dc6.c",
    ROOT / "runtime/src/dt1.c",
    ROOT / "runtime/src/ds1.c",
    Path(__file__).resolve(),
)


# ------------------------------------------------------------------ #
# Population: STRICT dirs==16 stratum (pure, test-drivable)           #
# ------------------------------------------------------------------ #

def population_from(archives: dict) -> list[dict]:
    """Census-OK DCCs whose detail has dirs EXACTLY 16 (not a substring
    accident), resolvable on disk; sha-deduped first-archive-owns.
    dirs in {1,4,8,32} — incl. the 4,204-file remainder tail — never
    qualify. Pure, so tests can drive it on synthetics."""
    cands = []
    for arch in lane.ARCH_ORDER:
        for rec in archives.get(arch, {}).get("records", []):
            c = lane.parse_record(arch, rec)
            if c is None:
                continue
            m = DIRS16_RE.search(c["detail"])
            if not m or int(m.group(1)) != 16:
                continue
            cands.append(c)
    cands.sort(key=lambda c: (c["path"], c["archive"]))
    return lane.dedupe(cands)


def load_population() -> list[dict]:
    """population_from over the real sweep census ([] = no evidence)."""
    state = lane.SWEEP / "state.json"
    if not state.is_file():
        return []
    try:
        data = json.loads(state.read_text())
    except (json.JSONDecodeError, OSError):
        return []
    return population_from(data.get("archives", {}))


# ------------------------------------------------------------------ #
# Hashed identities: decoder id + per-input re-hash                   #
# ------------------------------------------------------------------ #

def decoder_id() -> dict:
    """Hash named repository sources and recursive local C header dependencies.

    Extraction/census machinery is conservatively included; this does not
    attest the historical extraction run or the host compiler/system headers.
    """
    sources = set(DECODER_SOURCES)
    todo = list(sources)
    while todo:
        src = todo.pop()
        if src.suffix not in (".c", ".h", ".py"):
            continue
        for name in re.findall(r'^\s*#include "([^"\n]+)"',
                               src.read_text(), re.MULTILINE):
            header = ROOT / "runtime/include" / name
            if not header.is_file():
                header = src.parent / name
            if not header.is_file():
                raise FileNotFoundError(f"unresolved local include {src}: {name}")
            if header not in sources:
                sources.add(header)
                todo.append(header)
    files = {str(src.relative_to(ROOT)) if src.is_relative_to(ROOT) else str(src):
             hashlib.sha256(src.read_bytes()).hexdigest() for src in sources}
    return dict(kind="dcc16-verify/2", sources=files,
                combined=hashlib.sha256(json.dumps(files, sort_keys=True,
                    separators=(",", ":")).encode()).hexdigest())


def evidence_files(data: object, dec: dict) -> tuple[dict, str]:
    """Both resume and seed pass the same gate; old writers are never trusted."""
    if not isinstance(data, dict):
        return {}, "malformed envelope"
    if type(data.get("schema")) is not int or data["schema"] != EVIDENCE_SCHEMA:
        return {}, "historical/unsupported schema; re-decode required"
    if data.get("decoder_id") != dec:
        return {}, "decoder manifest mismatch; re-decode required"
    if not isinstance(data.get("files"), dict):
        return {}, "malformed files map"
    return data["files"], "matching schema and manifest"


def row_valid(row: object, sha: str, census_sha: str = "") -> bool:
    """Full-hash and structural gate. Prefix hashes cannot prove identity."""
    if not isinstance(row, dict) or row.get("verdict") != "AGREE":
        return False
    if not isinstance(sha, str) or not re.fullmatch(r"[0-9a-f]{64}", sha):
        return False
    if row.get("sha256") != sha or row.get("errors", []) != []:
        return False
    if census_sha and (census_sha != sha or row.get("census_sha") != census_sha):
        return False
    for key in ("frames", "fpd", "dirs", "size", "endpad_max", "pal0"):
        if type(row.get(key)) is not int:
            return False
    return (row.get("origin") in ("live", "seed")
            and isinstance(row.get("band", ""), str)
            and row["dirs"] == 16 and row["fpd"] > 0
            and row["frames"] == 16 * row["fpd"] and row["size"] > 0
            and 0 <= row["endpad_max"] < 8 and 0 < row["pal0"] <= 256
            and isinstance(row.get("fnv_all"), str)
            and re.fullmatch(r"[0-9a-f]{8}", row["fnv_all"]) is not None
            and isinstance(row.get("box0"), str)
            and re.fullmatch(r"[1-9][0-9]*x[1-9][0-9]*", row["box0"]) is not None)


def candidate_row_valid(row: object, c: dict) -> bool:
    return (row_valid(row, c["sha_now"], c["sha"])
            and all(row.get(k) == c[k] for k in
                    ("path", "archive", "fpd", "size", "detail")))


def plan(pop: list[dict], mine: dict, seed: dict) -> tuple[
        dict, list[dict], list[str], int]:
    """Plan from manifest-gated maps; never upgrade historical evidence."""
    accepted, pending, drift, dropped = {}, [], [], 0
    for c in pop:
        c["sha_now"] = hashlib.sha256(Path(c["full"]).read_bytes()).hexdigest()
        if c["sha"] and c["sha"] != c["sha_now"]:
            drift.append(c["path"])
        row = mine.get(c["path"])
        if candidate_row_valid(row, c):
            accepted[c["path"]] = dict(row)
            continue
        row = seed.get(c["path"])
        if candidate_row_valid(row, c):
            accepted[c["path"]] = dict(row, origin="seed")
        else:
            dropped += row is not None
            pending.append(c)
    return accepted, pending, drift, dropped


def probe_pick(pending_or_pop: list[dict], n: int) -> list[dict]:
    """Deterministic spread probe: smallest file per fpd stratum (size
    bounds decode cost), then stride samples to N."""
    if n <= 0 or not pending_or_pop:
        return []
    by_fpd: dict[int, list[dict]] = {}
    for c in pending_or_pop:
        by_fpd.setdefault(c["fpd"], []).append(c)
    picked = [min(by_fpd[fpd], key=lambda c: (c["size"], c["path"]))
              for fpd in sorted(by_fpd)]
    if len(picked) < n:
        rest = [c for c in pending_or_pop if c not in picked]
        stride = max(1, len(rest) // max(1, n - len(picked) + 1))
        picked += rest[::stride][:n - len(picked)]
    return picked[:n]


# ------------------------------------------------------------------ #
# Verify path: the unmodified machinery, one process per FILE          #
# ------------------------------------------------------------------ #

def verify_with(harness: lane.spot.Harness, c: dict) -> dict:
    """One file through lane.verify_sample; row upgraded to full-sha
    identity. The comparison is the spot-check's exact protocol: frame
    counts (C == Python == dirs*fpd == census), byte-identical full
    pixel blob, per-frame dims + FNV-1a, streams_exact == 1, sub-stream
    reads == declared, endpad C == Python in [0, 8)."""
    # Both decoders consume a private immutable snapshot of the hashed bytes.
    data = Path(c["full"]).read_bytes()
    if hashlib.sha256(data).hexdigest() != c["sha_now"]:
        raise ValueError("input changed after planning")
    snapshot = harness.run_dir / "input.dcc"
    snapshot.write_bytes(data)
    _errs, row = lane.verify_sample(harness, dict(c, full=str(snapshot)))
    row.update(sha256=c["sha_now"], census_sha=c["sha"], detail=c["detail"])
    return row


_HARNESS: lane.spot.Harness | None = None


def _worker_init(run_dir: str) -> None:
    global _HARNESS
    wdir = Path(run_dir) / f"p{os.getpid()}"
    wdir.mkdir(parents=True, exist_ok=True)
    _HARNESS = lane.spot.Harness(wdir)  # gcc+clang, -Wall -Wextra -Werror


def _verify(c: dict) -> dict:
    try:
        return verify_with(_HARNESS, c)
    except Exception as exc:  # one bad file must not kill the sweep
        return dict(path=c["path"], archive=c["archive"], band=lane.band_of(
                        c["size"]),
                    size=c["size"], fpd=c["fpd"], dirs=16, frames=0,
                    sha256=c.get("sha_now", c["sha"]), census_sha=c["sha"],
                    box0="", pal0=0, endpad_max=0, fnv_all="",
                    verdict="DISAGREE",
                    errors=[f"worker exception: {exc!r}"])


def _worker_loop(conn, run_dir: str) -> None:
    # Compiler and harness children inherit this private process group.
    os.setsid()
    try:
        _worker_init(run_dir)
        while True:
            c = conn.recv()
            if c is None:
                return
            conn.send(_verify(c))
    finally:
        conn.close()


def bounded_rows(work: list[dict], run_dir: Path, workers: int, deadline: float):
    """At most one in-flight file per worker; hard stop includes descendants.

    Linux/POSIX lane. No executor queue or shutdown(wait=True) can drain past
    the deadline. Kill/reap and report I/O add small teardown overhead.
    """
    ctx = multiprocessing.get_context("fork")
    slots = {}
    processes = []
    todo = iter(work)
    try:
        for _ in range(min(workers, len(work))):
            if time.monotonic() >= deadline:
                break
            parent, child = ctx.Pipe()
            proc = ctx.Process(target=_worker_loop, args=(child, str(run_dir)))
            proc.start()
            child.close()
            processes.append((proc, parent))
            c = next(todo)
            parent.send(c)
            slots[parent] = c
        while slots:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                return
            ready = wait(list(slots), timeout=remaining)
            for conn in ready:
                c = slots.pop(conn)
                try:
                    row = conn.recv()
                except EOFError as exc:
                    raise RuntimeError("decoder worker exited without a row") from exc
                yield c, row
                c = next(todo, None)
                if c is not None and time.monotonic() < deadline:
                    conn.send(c)
                    slots[conn] = c
    finally:
        for proc, conn in processes:
            # If killed before setsid(), never signal the parent's group.
            try:
                if os.getpgid(proc.pid) == proc.pid:
                    os.killpg(proc.pid, signal.SIGKILL)
                elif proc.is_alive():
                    proc.kill()
            except ProcessLookupError:
                pass
            conn.close()
        for proc, _ in processes:
            proc.join(timeout=2)
            if proc.is_alive():
                raise RuntimeError("worker did not terminate")


# ------------------------------------------------------------------ #
# Retention: prune worker trees + old run dirs                         #
# ------------------------------------------------------------------ #

def prune_runs(here: Path, keep: int = KEEP_RUNS) -> int:
    """Delete run dirs (worker outputs: regenerable) beyond the newest
    `keep`; state.json/report.json are never touched."""
    runs = sorted(d for d in here.glob("run-*") if d.is_dir())
    for d in runs[:-keep] if len(runs) > keep else []:
        shutil.rmtree(d, ignore_errors=True)
    return max(0, len(runs) - keep)


# ------------------------------------------------------------------ #
# Driver                                                               #
# ------------------------------------------------------------------ #

def run(runtree: Path = HERE, fresh: bool = False, seed_path: Path | None =
        None, budget_s: float = DEFAULT_BUDGET_S, workers: int | None = None,
        limit: int | None = None, probe_n: int = DEFAULT_PROBE,
        force_n: int = 0, pop: list[dict] | None = None) -> dict:
    """One sweep pass. Returns the report dict (also written to
    runtree/report.json); state in runtree/state.json. `pop` injects a
    synthetic population (tests); default is the real census stratum."""
    runtree.mkdir(parents=True, exist_ok=True)
    state_p, report_p = runtree / "state.json", runtree / "report.json"
    pruned = prune_runs(runtree)

    if pop is None:
        pop = load_population()
    if not pop:
        print(f"dcc16_verify: SKIP (no dirs=16 census evidence under "
              f"{lane.SWEEP}/state.json; run tools/asset_sweep_full.py)")
        return dict(status="SKIP", population=0)

    dec = decoder_id()
    provenance = {}

    def read_evidence(path: Path, label: str) -> dict:
        if not path.is_file():
            provenance[label] = dict(path=str(path), reason="absent")
            return {}
        raw = path.read_bytes()
        digest = hashlib.sha256(raw).hexdigest()
        # Preserve exact input evidence before replacing any state/report.
        history = runtree / "history"
        history.mkdir(exist_ok=True)
        backup = history / f"{label}-{digest}.json"
        if not backup.exists():
            backup.write_bytes(raw)
        try:
            data = json.loads(raw)
        except (ValueError, UnicodeError):
            data = None
        files, reason = evidence_files(data, dec)
        provenance[label] = dict(path=str(path), sha256=digest,
                                 preserved=str(backup), reason=reason,
                                 admitted_rows=len(files))
        return files

    mine = read_evidence(state_p, "state")
    if report_p.is_file():
        raw = report_p.read_bytes()
        history = runtree / "history"
        history.mkdir(exist_ok=True)
        (history / ("report-" + hashlib.sha256(raw).hexdigest() + ".json")).write_bytes(raw)
    if fresh:
        mine = {}
        provenance["fresh"] = True
    seed = read_evidence(seed_path, "seed") if seed_path is not None else {}
    seed_name = str(seed_path) if seed_path is not None else ""
    workers = workers or 2
    if workers < 1 or not math.isfinite(budget_s) or budget_s < 0:
        raise ValueError("workers must be positive and budget nonnegative")
    t_plan0 = time.time()
    accepted, pending, drift, dropped = plan(pop, mine, seed)
    # Forced live re-verification draws from the WHOLE population (a
    # valid existing row is exactly what "force" overrides): spread
    # probe first, then a stride slice — independent of prior verdicts.
    forced = probe_pick(pop, probe_n)
    seen = {c["path"] for c in forced}
    if force_n:
        rest = [c for c in pop if c["path"] not in seen]
        stride = max(1, len(rest) // (force_n + 1))
        for c in rest[::stride][:force_n]:
            if c["path"] not in seen:
                forced.append(c)
                seen.add(c["path"])
    t_plan = time.time() - t_plan0
    print(f"population {len(pop)} | identity-valid rows "
          f"{len(accepted)} (seeded {sum(1 for r in accepted.values() if r['origin'] == 'seed')}, "
          f"dropped-on-identity {dropped}) | census-sha drift {len(drift)} | "
          f"pending {len(pending)} (forced live {len(forced)}) | "
          f"plan+rehash {t_plan:.1f}s", flush=True)
    if limit:
        pending = pending[:limit]
    # Probe FIRST: a budget stop must still carry live seed validation;
    # skip pending entries already covered by the forced slice.
    work = forced + [c for c in pending if c["path"] not in seen]

    run_dir = runtree / f"run-{time.strftime('%Y%m%d-%H%M%S')}-{uuid.uuid4().hex[:8]}"
    run_dir.mkdir(parents=True)
    rows: dict[str, dict] = {}
    live_agree = live_frames = 0
    budget_stop = False
    deadline = time.monotonic() + budget_s
    t0 = time.time()

    def save_state() -> None:
        tmp = state_p.with_suffix(".tmp")
        tmp.write_text(json.dumps(dict(schema=EVIDENCE_SCHEMA, decoder_id=dec,
                                      files={**accepted, **rows}), indent=1))
        tmp.replace(state_p)

    # Forced rows cease to count immediately, even if their new decode times out.
    for c in forced:
        accepted.pop(c["path"], None)
    worker_error = ""
    save_state()
    try:
        for n, (c, row) in enumerate(bounded_rows(work, run_dir, workers, deadline), 1):
            row["origin"] = "live"
            if row.get("verdict") == "AGREE" and not candidate_row_valid(row, c):
                row = dict(row, verdict="DISAGREE", frames=0,
                           errors=["malformed live evidence"])
            rows[c["path"]] = row
            accepted[c["path"]] = row
            if row["verdict"] == "AGREE":
                live_agree += 1
                live_frames += row["frames"]
            if n % PROGRESS_EVERY == 0:
                save_state()
    except RuntimeError as exc:
        worker_error = str(exc)
    budget_stop = len(rows) < len(work) and time.monotonic() >= deadline
    # Concurrent source edits cannot be stamped with the pre-run identity.
    source_drift = decoder_id() != dec
    if source_drift:
        (runtree / f"invalidated-{uuid.uuid4().hex}.json").write_text(
            json.dumps(dict(decoder_id=dec, files=accepted), indent=1))
        accepted, rows = {}, {}
        live_agree = live_frames = 0

    # Cross-check forced probe rows against the rows they superseded.
    probe_mismatch: list[dict] = []
    if seed:
        for c in forced:
            s = seed.get(c["path"])
            r = rows.get(c["path"])
            if candidate_row_valid(s, c) and r and \
                    r.get("verdict") == "AGREE" and (
                    s.get("fnv_all") != r.get("fnv_all")
                    or s.get("box0") != r.get("box0")
                    or s.get("endpad_max") != r.get("endpad_max")):
                probe_mismatch.append(dict(path=c["path"], seed=s.get(
                    "fnv_all"), live=r.get("fnv_all")))

    all_rows = list(accepted.values())
    total = len(all_rows)
    agree_all = sum(1 for r in all_rows if r.get("verdict") == "AGREE")
    frames_all = sum(r.get("frames", 0) for r in all_rows)
    pct = 100.0 * agree_all / total if total else 0.0
    disagreed = total - agree_all
    seeded_n = sum(1 for r in all_rows if r.get("origin") == "seed")
    pending_left = [c["path"] for c in pop
                    if not candidate_row_valid(accepted.get(c["path"]), c)]
    report = dict(
        status="SOURCE_DRIFT" if source_drift else
               ("WORKER_ERROR" if worker_error else
               ("BUDGET_STOP" if budget_stop else
               ("MISMATCH" if probe_mismatch or disagreed else
                ("PARTIAL" if pending_left else "COMPLETE")))),
        schema=EVIDENCE_SCHEMA, provenance=provenance,
        source_drift=source_drift, worker_error=worker_error,
        stratum="STRICT census-OK dirs=16 DCCs (ASSET_SWEEP_FULL census)",
        population=len(pop), compared=total, agreed=agree_all,
        disagreed=disagreed, agreement_pct=round(pct, 3),
        frames=frames_all,
        live_verified=dict(files=len(rows), agree=live_agree,
                           frames=live_frames),
        seeded=seeded_n, seed_source=seed_name,
        seed_rows_dropped_on_identity=dropped,
        pending=pending_left, pending_count=len(pending_left),
        budget_stop=budget_stop, probe_mismatch=probe_mismatch,
        census_sha_drift=drift,
        per_fpd=rollup(all_rows, "fpd"),
        per_band=rollup(all_rows, "band", by_files_desc=True),
        per_archive=rollup(all_rows, "archive", by_files_desc=True),
        endpad_max=max((r["endpad_max"] for r in all_rows
                        if isinstance(r.get("endpad_max"), int)),
                       default=-1),
        decoder_id=dec,
        retention=dict(run_dir=str(run_dir), pruned_old_runs=pruned,
                       outputs="input.dcc + cur-a.{allbin,bin,ppm} per worker, "
                               "pruned post-run; state = hashes/counts"),
        budget=dict(budget_s=budget_s, wall_s=round(time.time() - t0, 2),
                    workers=workers, plan_s=round(t_plan, 2)),
        harness={k: str(v) for k, v in
                 (_HARNESS.binaries.items() if _HARNESS else [])},
    )
    for _ in range(3):  # retention: prune the worker tree (retry: the
        shutil.rmtree(run_dir, ignore_errors=True)  # fs may lag teardown)
        if not run_dir.exists():
            break
        time.sleep(0.3)
    report["retention"]["worker_tree_pruned"] = not run_dir.exists()
    report_p.write_text(json.dumps(report, indent=1))
    save_state()
    print(f"\nDCC16-VERIFY: {total} files / {frames_all} frames / "
          f"agreement {agree_all}/{total} = {pct:.3f}%  "
          f"(live this run: {live_agree} files / {live_frames} frames; "
          f"seeded: {seeded_n}; disagreements {total - agree_all}; "
          f"pending {len(pending_left)}"
          f"{'; BUDGET STOP' if budget_stop else ''})")
    if probe_mismatch:
        print(f"SEED PROBE MISMATCH: {probe_mismatch}")
    return report


def rollup(rows: list[dict], key: str, by_files_desc: bool = False) -> dict:
    out: dict[str, dict] = {}
    for r in rows:
        d = out.setdefault(str(r.get(key)), dict(files=0, frames=0,
                                                 agree=0))
        d["files"] += 1
        d["frames"] += r.get("frames", 0)
        d["agree"] += 1 if r.get("verdict") == "AGREE" else 0
    if by_files_desc:
        return dict(sorted(out.items(), key=lambda kv: -kv[1]["files"]))
    return dict(sorted(out.items()))


def main() -> int:
    argv = sys.argv[1:]

    def opt(name: str, default: str | None = None) -> str | None:
        return argv[argv.index(name) + 1] if name in argv else default

    seed = opt("--seed")
    rep = run(
        runtree=Path(opt("--out", str(HERE))),
        fresh="--fresh" in argv,
        seed_path=Path(seed) if seed else None,
        budget_s=float(opt("--budget-s", DEFAULT_BUDGET_S)),
        workers=int(opt("--workers", 0)) or None,
        limit=int(opt("--limit", 0)) or None,
        probe_n=int(opt("--probe", DEFAULT_PROBE)),
        force_n=int(opt("--force", 0)),
    )
    if rep.get("status") == "SKIP":
        return 0
    if (rep.get("probe_mismatch") or rep.get("disagreed")
            or rep.get("source_drift") or rep.get("worker_error")):
        return 1
    return 0 if not rep.get("pending_count") else 2  # 2 = partial


if __name__ == "__main__":
    sys.exit(main())
