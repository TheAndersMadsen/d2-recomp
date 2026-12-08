#!/usr/bin/env python3
"""Explicit acceptance index for completed fleet acceptance reports (w36-acceptance-media-evidence).

Successor of the completed w34-acceptance-snapshot (itself successor of the
terminal w32-acceptance-refresh): the current aggregate selection is still
the root-observed wave-29 freeze
build/privatebuild/aggregate/20261007T193307Z-cvv62sc3 (117 PASS /
0 FAIL / 4 INCOMPLETE, 121 rows); the old wave-25 aggregate record is kept
as an explicitly historical entry, and recorded claim hashes are never
rehashed against live files to clear drift.

w36 addition: root's focused registered-lane media build
(`make CC=gcc BUILD_DIR=build/root-media-verification-20261007
test-cine-rate test-audio-async`, 2026-10-07, successful) is incorporated
for exactly what it is — availability-only evidence plus dated provenance.
That run recorded no immutable hash manifest, and the wave-29 freeze's 121
rows contain no test-cine-rate/test-audio-async row, so both wave-31
entries keep integration "pending": a focused verified run never becomes
lane integration, and no hash is invented for it.

Indexes ONLY the acceptance reports listed in an explicit manifest: for each
entry it measures the live SHA-256 of the report, re-checks every recorded
claim hash against the live tree, and records whether the private evidence
artifacts are actually present. The result is one private JSON document.

Honesty contract (enforced by construction):
  - Selection is explicit. The tool never scans docs/fleet, never reads
    status/outbox prose, and never treats "READY TO COMMIT", mtimes or
    recency as acceptance. An entry is indexed only if its manifest record
    sets "accepted": true and cites a non-empty "root_context" (where root
    verified the acceptance). Nothing else is eligible, ever.
  - Statuses are exactly: frozen (every claim matches live bytes and every
    required evidence artifact is present), current_drift (a live file no
    longer matches its recorded claim hash, or a recorded count disagrees),
    missing_private (report, claimed file or required evidence is absent),
    pending_integration (frozen and complete but its manifest-recorded
    integration into shared lanes/canonical surfaces has not happened).
    Drift invalidates the *currency* of a claim, never the recorded frozen
    acceptance itself: frozen results describe their recorded bytes only.
  - Claim hashes are transcribed from the report text or from a verified
    observation recorded in "claim_source". Unclaimed evidence files are
    reported as availability + observed hash only ("claimed": false).
  - No percentage estimator, no completeness score, no "all green" rollup:
    the summary counts statuses, nothing else.
  - Read-only over the repo: files are opened for reading only; the only
    subprocess is a read-only `git rev-parse HEAD` for provenance (failure
    tolerated). The only file written is the output JSON (private build/
    output by default, or --stdout for no writes at all).
  - Python stdlib only; no network; no builds; no games run.

Usage:
  python3 tools/fleet_acceptance_index.py                 # default manifest, write private JSON
  python3 tools/fleet_acceptance_index.py --check         # exit 0 iff every entry is frozen
  python3 tools/fleet_acceptance_index.py --stdout        # print JSON, write nothing
  python3 tools/fleet_acceptance_index.py --manifest PATH # explicit replacement manifest
  python3 tools/fleet_acceptance_index.py --out PATH      # exact output file (else unique run dir)
  python3 tools/fleet_acceptance_index.py --print-manifest

Exit codes: 0 ok (or all frozen under --check), 2 usage/validation error,
3 --check found non-frozen entries.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import random
import string
import subprocess
import sys
import time
from pathlib import Path

SCHEMA = "fleet-acceptance-index/1"
TOOL = "tools/fleet_acceptance_index.py"
DEFAULT_OUT_PARENT = Path("build/w36-acceptance-media-evidence/acceptance-index")
STATUSES = ("frozen", "current_drift", "missing_private", "pending_integration")


def _is_sha256(value: object) -> bool:
    return (
        isinstance(value, str)
        and len(value) == 64
        and all(c in "0123456789abcdef" for c in value)
    )


# Explicit accepted selection (carried forward from the w32-acceptance-refresh
# re-verification, plus the wave-29 aggregate freeze). Every claim hash below
# is transcribed from a root-verified source — the w32 re-verification, the
# wave-29 freeze's own source-sha256.json (run
# build/privatebuild/aggregate/20261007T193307Z-cvv62sc3, root-observed as
# PID 557647 and collected per FLEET_WAVE32), or the root verifier runs named
# in each root_context — and was re-verified against this worktree on
# 2026-10-07 by w34-acceptance-snapshot (see docs/fleet/ACCEPTANCE_INDEX.md
# and the w34-acceptance-snapshot status file for the exact commands and
# output). w36-acceptance-media-evidence (2026-10-07) re-verified all
# report hashes unchanged and added root's focused registered-lane media
# build (build/root-media-verification-20261007 — no immutable hash
# manifest recorded by that run) as availability-only evidence on the two
# wave-31 entries; recorded hashes and the four-status semantics are
# carried forward untouched. Drifting live files (e.g. tools/check_all.sh after the freeze,
# platform/host/cine_binding.[ch] after the w32 re-verification) keep their
# recorded hashes and show honestly as current_drift: hashes are never
# re-recorded from live bytes to clear drift. A missing or false "accepted"
# flag, or an empty "root_context", makes the manifest invalid: the tool
# refuses to guess.
DEFAULT_MANIFEST = {
    "schema": SCHEMA,
    "note": (
        "Explicitly selected completed acceptance reports only. READY text, "
        "recency and presence are never acceptance. Add entries by editing "
        "this manifest (or pass --manifest); never by autodetection."
    ),
    "entries": [
        {
            "id": "world-save-real-parse",
            "domain": "world/save",
            "title": "Sealed w24-world-play saves: full-parser acceptance (w28-real-save)",
            "accepted": True,
            "root_context": (
                "docs/fleet/REAL_SAVE_PARSE.md records the verified run "
                "(build/w28-real-save/run-i3x9y4s1, gcc+clang 12/12 full parses, "
                "byte-exact roundtrips); root accepted the wave-28 report."
            ),
            "report": "docs/fleet/REAL_SAVE_PARSE.md",
            "claims": [
                {
                    "path": "build/w24-world-play/run-3fneosm3/frozen/build/state4/files/Diablo II/Save/SaveHero.d2s",
                    "sha256": "be543a0e25c662ef2fb4c3fe88fea8c535e7db847c5c53c4e17584f623bda812",
                    "claim_source": "report: sealed first save SHA256",
                },
                {
                    "path": "build/w24-world-play/run-3fneosm3/frozen/build/state6/files/Diablo II/Save/SaveHero.d2s",
                    "sha256": "e769d3235ecbd45759e18853bef0bd7c52e61fe27d6aa0c6c1adc7862bdea6a8",
                    "claim_source": "report: sealed second save SHA256",
                },
                {
                    "path": "runtime/src/d2s.c",
                    "sha256": "4f58604dfbb8542de539e3c38f3eeba8ea3b8c504878efdb9fc9d08aa5f71894",
                    "claim_source": "report: Frozen runtime SHA256s",
                },
                {
                    "path": "runtime/src/d2s_itemdb.c",
                    "sha256": "7bf23d3f8d619b12659dc70d62bfa832df508a4929b154ff6de17ddf9264a728",
                    "claim_source": "report: Frozen runtime SHA256s",
                },
                {
                    "path": "runtime/include/d2r/d2s.h",
                    "sha256": "d194ab8a0a6f9260429a120b7ea92d80c691d208577bdc473703ed308f26ebf2",
                    "claim_source": "report: Frozen runtime SHA256s",
                },
                {
                    "path": "runtime/include/d2r/d2s_itemdb.h",
                    "sha256": "7c6e5a76c48bdd96432cb69b6ccf55d8efe8e5904811a31353327ad7469a08ac",
                    "claim_source": "report: Frozen runtime SHA256s",
                },
            ],
            "evidence": [
                {"path": "build/w24-world-play/run-3fneosm3", "role": "sealed save artifacts + artifact-seal.json", "required": True},
                {"path": "build/w28-real-save/run-i3x9y4s1/inputs.json", "role": "verified input manifest", "required": True},
                {"path": "build/w28-real-save/run-i3x9y4s1/gcc.log", "role": "gcc verification log", "required": True},
                {"path": "build/w28-real-save/run-i3x9y4s1/clang.log", "role": "clang verification log", "required": True},
            ],
            "integration": "integrated",
            "notes": (
                "Acceptance is closed for these two game-produced saves only; "
                "files-based reload with fresh registry remains the w24 limit "
                "and w26-registry-reload keeps sole boot/canonical ownership."
            ),
        },
        {
            "id": "input-fix-edge",
            "domain": "input",
            "title": "Scaled top/left edge input fix (w28-input-fix over w26-input-path)",
            "accepted": True,
            "root_context": (
                "docs/fleet/GAME_INPUT_PATH.md wave-28 verification: 2,091 checks "
                "0 failures across gcc/clang/clang-san lanes; runs retained under "
                "build/w28-input-fix/; root accepted the wave-28 report. The full "
                "regression is now a shared lane: test-game-input-path{,-sanitize} "
                "PASS x4 in the wave-29 freeze cvv62sc3."
            ),
            "report": "docs/fleet/GAME_INPUT_PATH.md",
            "claims": [
                {
                    "path": "build/w26-input-path/run-73z3qt1f/frozen/tests/astra_wave26/game_input_path_test.c",
                    "sha256": "2485c24241740b4166af1a9d1925985e15630dea0141226b237afa9730dcfdc4",
                    "claim_source": "report: Test SHA256 (wave26 frozen copy, historical)",
                },
                {
                    "path": "tests/astra_wave26/game_input_path_test.c",
                    "sha256": "a55303c3149a98553f29a29bdec651641ff4a4dffd18e97988b1f5dc7ed3a563",
                    "claim_source": (
                        "w29-acceptance-index observation 2026-10-07: live wave28-fixed "
                        "test (the wave26 hash above is intentionally superseded); "
                        "same hash recorded by the cvv62sc3 source-sha256.json"
                    ),
                },
            ],
            "evidence": [
                {"path": "build/w28-input-fix/run-e65f__oc", "role": "pre-fix regression (4 failures)", "required": True},
                {"path": "build/w28-input-fix/run-v5inln0w", "role": "fix, unchanged 1,858-check regression", "required": True},
                {"path": "build/w28-input-fix/run-y3x3ncv0", "role": "fix, expanded 2,091-check regression", "required": True},
                {"path": "build/w26-input-path/run-73z3qt1f/manifest.json", "role": "wave26 frozen input SHA256 manifest", "required": False},
            ],
            "integration": "integrated",
            "notes": (
                "Integrated: the full 2,091-check regression now runs as shared "
                "aggregate lanes test-game-input-path{,-sanitize}, PASS x4 "
                "(gcc+clang) in the wave-29 freeze cvv62sc3 — '2091 checks, "
                "0 failures (all contracts)' in both plain lane logs, per the "
                "w28-input-fix outbox approval ('full regression, not only "
                "--core'). Synthetic windows only; real-window capture/startup "
                "stays open. SDL composition remains not the world-play input "
                "backend; no boot/canonical claim."
            ),
        },
        {
            "id": "aggregate-117-4",
            "domain": "aggregate",
            "title": "Frozen wave-29 aggregate: 117 PASS / 0 FAIL / 4 INCOMPLETE of 121 rows (cvv62sc3)",
            "accepted": True,
            "root_context": (
                "docs/fleet/FLEET_STATUS.md wave-29 acceptance snapshot, run "
                "build/privatebuild/aggregate/20261007T193307Z-cvv62sc3: root "
                "observed the aggregate as PID 557647 and directed collection "
                "without duplication (FLEET_WAVE32; docs/fleet/outbox/root-wave32.md); "
                "it finished normally at 19:44:09Z and w32-build-finish collected "
                "it. w34-acceptance-snapshot recounted results.json live on "
                "2026-10-07: 121 rows = 117 PASS / 0 FAIL / 4 INCOMPLETE, 105 "
                "shared lanes with no status changes vs the wave-25 baseline "
                "plus 16 new rows, and re-verified the source anchors below "
                "against live bytes."
            ),
            "report": "docs/fleet/FLEET_STATUS.md",
            "claims": [
                {
                    "path": "Makefile",
                    "sha256": "e58a3d90183d105175b13d6ea323f6ea17bf4acd886fe8ebaa124b26d7d8e694",
                    "claim_source": (
                        "run cvv62sc3 source-sha256.json; live bytes re-verified "
                        "by w34-acceptance-snapshot 2026-10-07"
                    ),
                },
                {
                    "path": "tools/check_all.sh",
                    "sha256": "c41292e2556732209b0b0f5d69955bbc90db51b653ef09fa92b9faff4b578551",
                    "claim_source": (
                        "run cvv62sc3 source-sha256.json; the live file was "
                        "extended after the freeze (roster lists gaining "
                        "FLEET_WAVE30/31/32, recorded by privatebuild as live "
                        "drift) — recorded hash intentionally kept, never "
                        "rehashed to clear drift"
                    ),
                },
                {
                    "path": "tests/astra_wave26/game_input_path_test.c",
                    "sha256": "a55303c3149a98553f29a29bdec651641ff4a4dffd18e97988b1f5dc7ed3a563",
                    "claim_source": (
                        "run cvv62sc3 source-sha256.json (input-lane source "
                        "hashed at freeze time); live bytes re-verified by "
                        "w34-acceptance-snapshot 2026-10-07"
                    ),
                },
            ],
            "facts": [
                {
                    "path": "build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/results.json",
                    "list_key": "results",
                    "status_key": "status",
                    "expect": {"PASS": 117, "INCOMPLETE": 4},
                    "claim_source": (
                        "report: 117 PASS / 0 FAIL / 4 INCOMPLETE (121 rows); "
                        "recounted live 2026-10-07 by w34-acceptance-snapshot"
                    ),
                }
            ],
            "evidence": [
                {"path": "build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/results.json", "role": "per-lane results", "required": True},
                {"path": "build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/summary.tsv", "role": "lane summary", "required": True},
                {"path": "build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/source-sha256.json", "role": "frozen source hash manifest", "required": True},
                {"path": "build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/drift.json", "role": "frozen drift record vs the wave-25 baseline", "required": False},
                {"path": "build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/fixture-sha256.json", "role": "frozen fixture hashes", "required": False},
                {"path": "build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/gcc-test-game-input-path.log", "role": "input lane gcc: 2091 checks, 0 failures", "required": True},
                {"path": "build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/clang-test-game-input-path.log", "role": "input lane clang: 2091 checks, 0 failures", "required": True},
                {"path": "build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/gcc-test-game-input-path-sanitize.log", "role": "input lane gcc sanitized", "required": False},
                {"path": "build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/clang-test-game-input-path-sanitize.log", "role": "input lane clang sanitized", "required": False},
            ],
            "integration": "integrated",
            "notes": (
                "This is the current aggregate selection; the wave-25 "
                "aggregate-103-2 entry below is kept as an explicitly "
                "historical record. 121 rows = 59 default targets x 2 "
                "compilers + apple-core x2 + repo-guard; 105 shared lanes "
                "repeated the wave-25 statuses exactly (0 changes) and 16 rows "
                "are new lanes (test-d2s-initial{,-sanitize}, "
                "test-save-itemdb, test-d2s-bundle, "
                "test-dispatch-integration{,-sanitize}, "
                "test-game-input-path{,-sanitize}). The 4 INCOMPLETE rows are "
                "the preserved structural private-fixture skips "
                "(test-save-header x2 skipped=3 inherited; test-d2s-bundle x2 "
                "skipped=2 by design) — exit 1 is exactly those rows, not test "
                "failures, so this is not an 'all checks pass' claim. Build "
                "rules drifted after the freeze (check_all.sh rosters "
                "gained FLEET_WAVE30/31/32 during the succession) and are "
                "actively owned by w34-buildmedialanes; the frozen snapshot "
                "describes the hashed sources of its run only."
            ),
        },
        {
            "id": "aggregate-103-2",
            "domain": "aggregate",
            "title": "HISTORICAL frozen wave-25 aggregate: 103 PASS / 2 INCOMPLETE of 105 lanes (superseded by aggregate-117-4)",
            "accepted": True,
            "root_context": (
                "docs/fleet/FLEET_STATUS.md wave-25 acceptance snapshot, run "
                "build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4; "
                "successor recount verified summary.tsv/results.json = 103/0/2. "
                "Kept as a historical record after the wave-29 freeze "
                "(cvv62sc3) replaced it as the current aggregate selection."
            ),
            "report": "docs/fleet/FLEET_STATUS.md",
            "claims": [
                {
                    "path": "Makefile",
                    "sha256": "f2a000d55500625127167198b44bc71e8d5f87176309b5e03e5f2096c9ba8cbd",
                    "claim_source": "report: live Makefile byte-matches frozen copy (successor verification)",
                },
                {
                    "path": "tools/check_all.sh",
                    "sha256": "ef75f7fda688d64b2f61c8a28a91e26d54197f5040e65dc3ca67176442f437e8",
                    "claim_source": "report: live check_all.sh byte-matches frozen copy (successor verification)",
                },
            ],
            "facts": [
                {
                    "path": "build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/results.json",
                    "list_key": "results",
                    "status_key": "status",
                    "expect": {"PASS": 103, "INCOMPLETE": 2},
                    "claim_source": "report: 103 PASS / 0 FAIL / 2 INCOMPLETE (105 rows)",
                }
            ],
            "evidence": [
                {"path": "build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/results.json", "role": "per-lane results", "required": True},
                {"path": "build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/summary.tsv", "role": "lane summary", "required": True},
                {"path": "build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/source-sha256.json", "role": "frozen source hashes", "required": False},
                {"path": "build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/drift.json", "role": "frozen drift record", "required": False},
            ],
            "integration": "integrated",
            "notes": (
                "HISTORICAL: superseded as the current aggregate selection by "
                "aggregate-117-4 (wave-29 freeze cvv62sc3, which repeats all "
                "105 of these lanes with no status changes and adds 16 rows). "
                "Frozen snapshot only: describes the hashed sources of its run. "
                "Not an 'all checks pass' claim; the 2 INCOMPLETE lanes are the "
                "preserved structural fixture skips. Build rules are actively "
                "owned by w34-buildmedialanes and may drift."
            ),
        },
        {
            "id": "memory-admission-review",
            "domain": "memory",
            "title": "Independent memory admission review of the w24 recovery package (w26)",
            "accepted": True,
            "root_context": (
                "docs/fleet/MEMORY_ADMISSION_REVIEW.md: bounded review passed, no "
                "blocking runtime defect; integration evidence "
                "build/w26-memory-review/integration-b9xp7cpw/verification.json; "
                "root accepted the wave-26 review."
            ),
            "report": "docs/fleet/MEMORY_ADMISSION_REVIEW.md",
            "claims": [
                {
                    "path": "tests/astra_wave26/memory_admission_integration_test.c",
                    "sha256": "c2f8ed66f3c7f1be526464119092024110ee2d9a73827e2c44a9986205f56459",
                    "claim_source": "w29-acceptance-index observation 2026-10-07",
                },
            ],
            "evidence": [
                {"path": "build/w26-memory-review/integration-b9xp7cpw/verification.json", "role": "integration verification result", "required": True},
                {"path": "build/w26-memory-review/review-wad8skdd", "role": "independent review run", "required": False},
            ],
            "integration": "integrated",
            "notes": (
                "Production tracking stays disabled and is not approved by the "
                "review; acceptance covers the bounded opt-in contract only."
            ),
        },
        {
            "id": "bink-binding-review",
            "domain": "bink",
            "title": "Independent Bink binding review of the w23 lifecycle package (w26)",
            "accepted": True,
            "root_context": (
                "docs/fleet/BINK_BINDING_REVIEW.md: bounded review passed, no "
                "correctness defect within the documented serialized contract; "
                "runs retained under build/w26-bink-review/; root accepted the "
                "wave-26 review."
            ),
            "report": "docs/fleet/BINK_BINDING_REVIEW.md",
            "claims": [
                {
                    "path": "tests/astra_wave26/bink_binding_review_test.c",
                    "sha256": "272513a121cd3f6bb63cfe76eaa79551c5b7e600dcaf3fc8f9b32826897834fc",
                    "claim_source": "w29-acceptance-index observation 2026-10-07",
                },
            ],
            "evidence": [
                {"path": "build/w26-bink-review/verify-9tz0vu3t", "role": "owner fixture replay", "required": True},
                {"path": "build/w26-bink-review/real-ktf4mi97", "role": "real-media open attempt (blocked: missing exact metadata)", "required": False},
                {"path": "build/w26-bink-review/review-wf_5nemo", "role": "independent review fixture run", "required": True},
                {"path": "build/w26-bink-review/live-icqb8beu", "role": "live replay of 522-check async-source suite", "required": False},
            ],
            "integration": "integrated",
            "notes": (
                "Nothing here establishes playback or enables production "
                "imports; successful real-media guest open stays blocked on "
                "exact metadata (w28 metadata query owns that lane)."
            ),
        },
        {
            "id": "cine-rate-exact",
            "domain": "cine",
            "title": "Exact Bink header rate query with real-clock replay (w31-cine-rate)",
            "accepted": True,
            "root_context": (
                "Root independently re-ran the w31-cine-rate frozen-source "
                "verifier as build/w31-cine-rate/verify-4bugrgdp: GCC and "
                "Clang general decoder suites each report 'cine_test: 6743 "
                "checks, 0 failures', and the bounded GCC real decode reports "
                "'real clock: rate=12/1 video=184 audio=353 "
                "duration=15.333333000 last_pts=15.250000000 EOF=true "
                "errors=0 PASS' (184 video frames at exactly 12 fps). That "
                "run's hashes.json is byte-identical to the report's recorded "
                "verify-gvo1zijv hashes. On 2026-10-07 22:09Z root "
                "additionally ran the registered focused lane successfully "
                "(make CC=gcc BUILD_DIR=build/root-media-verification-20261007 "
                "test-cine-rate test-audio-async); that run recorded no "
                "immutable hash manifest, so it is indexed below as "
                "availability-only evidence — never as a claim or as an "
                "integration."
            ),
            "report": "docs/fleet/CINE_RATE.md",
            "claims": [
                {
                    "path": "tests/astra_wave31/cine_rate_test.c",
                    "sha256": "89379d0ddc6f3bd9a60bf128942dfd503bd232d7d2b496267b69fc47030fe00b",
                    "claim_source": (
                        "run build/w31-cine-rate/verify-4bugrgdp hashes.json; "
                        "live bytes re-verified by w32-acceptance-refresh "
                        "2026-10-07"
                    ),
                },
                {
                    "path": "platform/host/cine.h",
                    "sha256": "7ad850b762715d61aaf81bf8223b144ac5c2ce4b26fa110c451f525c8f4640d9",
                    "claim_source": (
                        "run build/w31-cine-rate/verify-4bugrgdp hashes.json; "
                        "live bytes re-verified by w32-acceptance-refresh "
                        "2026-10-07"
                    ),
                },
                {
                    "path": "platform/host/cine_ffmpeg.c",
                    "sha256": "520baf8bcf26df5241bd808ba41ee57e9d69ee566d665b8d9186f16a8f8cd974",
                    "claim_source": (
                        "run build/w31-cine-rate/verify-4bugrgdp hashes.json; "
                        "live bytes re-verified by w32-acceptance-refresh "
                        "2026-10-07"
                    ),
                },
                {
                    "path": "platform/host/cine_binding.c",
                    "sha256": "50789a999c533b6567a194b4ac45d045b322cd01fdeb513d76ac8f32cce5920b",
                    "claim_source": (
                        "run build/w31-cine-rate/verify-4bugrgdp hashes.json; "
                        "live bytes re-verified by w32-acceptance-refresh "
                        "2026-10-07; live drift observed by "
                        "w34-acceptance-snapshot 2026-10-07 — recorded hash "
                        "kept, never rehashed"
                    ),
                },
                {
                    "path": "platform/host/cine_binding.h",
                    "sha256": "343dc8040cf7ff8ebd03794c00aa9c0186d6d7c4d4f86083be63639d86122310",
                    "claim_source": (
                        "run build/w31-cine-rate/verify-4bugrgdp hashes.json; "
                        "live bytes re-verified by w32-acceptance-refresh "
                        "2026-10-07; live drift observed by "
                        "w34-acceptance-snapshot 2026-10-07 — recorded hash "
                        "kept, never rehashed"
                    ),
                },
                {
                    "path": "platform/host/cine_test.c",
                    "sha256": "d9e9c6b1ef5536385aecbc0afadbfad97fa5f15755f9b3957b8cf5930c1f5f0d",
                    "claim_source": (
                        "run build/w31-cine-rate/verify-4bugrgdp hashes.json; "
                        "live bytes re-verified by w32-acceptance-refresh "
                        "2026-10-07"
                    ),
                },
            ],
            "evidence": [
                {"path": "build/w31-cine-rate/verify-4bugrgdp/gcc-general.log", "role": "GCC general decoder suite log (6743 checks, 0 failures)", "required": True},
                {"path": "build/w31-cine-rate/verify-4bugrgdp/clang-general.log", "role": "Clang general decoder suite log (6743 checks, 0 failures)", "required": True},
                {"path": "build/w31-cine-rate/verify-4bugrgdp/gcc-test.log", "role": "GCC structural/lifecycle/rate log incl. real-clock replay (rate=12/1, video=184)", "required": True},
                {"path": "build/w31-cine-rate/verify-4bugrgdp/hashes.json", "role": "frozen source hash manifest of the root-verified run", "required": True},
                {"path": "build/w31-cine-rate/verify-4bugrgdp/clang-test.log", "role": "Clang lane log; real decode honestly SKIP (no private sample supplied)", "required": False},
                {"path": "build/w31-cine-rate/verify-4bugrgdp/frozen", "role": "frozen source copy of the run", "required": False},
                {"path": "build/root-media-verification-20261007/cine_rate_test", "role": "root's 2026-10-07 registered-lane media build artifact (test-cine-rate, gcc); availability + observed hash only — the run recorded no hash manifest, so no claim is anchored to this derived binary", "required": False},
            ],
            "integration": "pending",
            "notes": (
                "Still pending: the focused cine-rate regression has no lane "
                "in the wave-29 freeze (its 121 rows contain no cine-rate "
                "target), and it stays pending until root accepts aggregate "
                "freeze rows for it — READY text never flips it. Lane "
                "registration (Makefile test-cine-rate{,-sanitize} + "
                "check_all.sh representatives, registered by w34-buildmedia-"
                "lanes, build rules now owned by w36-buildframe) and root's "
                "successful focused media build of 2026-10-07 "
                "(build/root-media-verification-20261007, indexed above as "
                "availability-only evidence) are provenance, not integration: "
                "that run recorded no immutable hash manifest, so no hash is "
                "invented for it. The live platform/host/cine_binding.{c,h} "
                "drift vs the recorded w31 hashes is legitimate later binding "
                "work; the recorded hashes stay and are never overwritten to "
                "hide it. Real decode evidence is one GCC traversal "
                "of one private BIKi stream: Clang and sanitizer lanes "
                "explicitly skip the private sample, and one stream is not "
                "coverage of all four Bink versions. No playback activation, "
                "scheduling policy, vendor audio sync, boot/canonical or "
                "decoder-bridge claim: w31-cine-bridge owns the new opt-in "
                "decoder bridge and w36-combat is now sole boot/canonical "
                "owner."
            ),
        },
        {
            "id": "audio-async-lifecycle",
            "domain": "audio",
            "title": "Audio async stop/natural lifecycle fixture with negative control (w31-audio-async)",
            "accepted": True,
            "root_context": (
                "Root independently re-ran the w31-audio-async verifier as "
                "build/w31-audio-async/run-araid1ng (its 38-input "
                "inputs.json is byte-identical to the report's recorded "
                "run-i7t_0nvr): GCC and Clang ASan+UBSan lanes each compile "
                "exit 0 and pass 'stop PASS held callback, guest join, close "
                "once, arena last', 'natural PASS ...' and 'audio async "
                "lifecycle: PASS SDL dummy / real COM PCM / session "
                "teardown'; both --skip-close negative controls "
                "deterministically FAIL 'atomic_load(&p->active) == 0' "
                "(line 125, exit 1 — expected assertion sensitivity, not "
                "cleanup acceptance). On 2026-10-07 22:10Z root "
                "additionally ran the registered focused lane successfully "
                "(make CC=gcc BUILD_DIR=build/root-media-verification-20261007 "
                "test-cine-rate test-audio-async: positive run exit 0 plus "
                "the published --skip-close negative control exiting exactly "
                "1 with 'atomic_load(&p->active) == 0'); that run recorded "
                "no immutable hash manifest, so it is indexed below as "
                "availability-only evidence — never as a claim or as an "
                "integration."
            ),
            "report": "docs/fleet/AUDIO_ASYNC_LIFECYCLE.md",
            "claims": [
                {
                    "path": "tests/astra_wave31/audio_async_lifecycle_test.c",
                    "sha256": "922d60ce3b66f8af0a01ff011686f4196945371162ea14aa3feba853e95d8eb4",
                    "claim_source": (
                        "run build/w31-audio-async/run-araid1ng inputs.json "
                        "(= run-i7t_0nvr inputs.json); live bytes re-verified "
                        "by w32-acceptance-refresh 2026-10-07"
                    ),
                },
                {
                    "path": "platform/apple/apple_session.c",
                    "sha256": "d87d99d0476c784650b93542283a21d372aec1a4f2d97b81970b4e25c72f96f5",
                    "claim_source": (
                        "run build/w31-audio-async/run-araid1ng inputs.json "
                        "(= run-i7t_0nvr inputs.json); live bytes re-verified "
                        "by w32-acceptance-refresh 2026-10-07"
                    ),
                },
                {
                    "path": "platform/apple/apple_audio.c",
                    "sha256": "15c6f527ec25f799d27b01865c75bad569eac59a504fae36b2cad5a56a59ab98",
                    "claim_source": (
                        "run build/w31-audio-async/run-araid1ng inputs.json "
                        "(= run-i7t_0nvr inputs.json); live bytes re-verified "
                        "by w32-acceptance-refresh 2026-10-07"
                    ),
                },
                {
                    "path": "platform/apple/apple_lifecycle.c",
                    "sha256": "a7cd22e282f189cc0fed82f05f8d4967cdb4476683be3ee54257b852515a0fd7",
                    "claim_source": (
                        "run build/w31-audio-async/run-araid1ng inputs.json "
                        "(= run-i7t_0nvr inputs.json); live bytes re-verified "
                        "by w32-acceptance-refresh 2026-10-07"
                    ),
                },
                {
                    "path": "platform/host/sdl_audio.c",
                    "sha256": "d01fea355fdc52c80b76443ffff1d8e81790b685899c2c3269fee0218b688a4c",
                    "claim_source": (
                        "run build/w31-audio-async/run-araid1ng inputs.json "
                        "(= run-i7t_0nvr inputs.json); live bytes re-verified "
                        "by w32-acceptance-refresh 2026-10-07"
                    ),
                },
                {
                    "path": "platform/host/game_session.c",
                    "sha256": "00dc7247084266d77f67b51aa33268a1833668a3f14cbe0e0852b8e681c8959b",
                    "claim_source": (
                        "run build/w31-audio-async/run-araid1ng inputs.json "
                        "(= run-i7t_0nvr inputs.json); live bytes re-verified "
                        "by w32-acceptance-refresh 2026-10-07"
                    ),
                },
                {
                    "path": "runtime/src/dsound_adapters.c",
                    "sha256": "362209922f1fc759f7475a983d5757804719c92d0f7fd87becaaf00927967270",
                    "claim_source": (
                        "run build/w31-audio-async/run-araid1ng inputs.json "
                        "(= run-i7t_0nvr inputs.json); live bytes re-verified "
                        "by w32-acceptance-refresh 2026-10-07"
                    ),
                },
                {
                    "path": "runtime/src/mixer.c",
                    "sha256": "9ea5967551aa8080d69a3e4a9628f196fbf546524fd743ee30d180fa474b549c",
                    "claim_source": (
                        "run build/w31-audio-async/run-araid1ng inputs.json "
                        "(= run-i7t_0nvr inputs.json); live bytes re-verified "
                        "by w32-acceptance-refresh 2026-10-07"
                    ),
                },
            ],
            "evidence": [
                {"path": "build/w31-audio-async/run-araid1ng/gcc-positive.log", "role": "GCC ASan+UBSan positive run: stop/natural/lifecycle PASS", "required": True},
                {"path": "build/w31-audio-async/run-araid1ng/clang-positive.log", "role": "Clang ASan+UBSan positive run: stop/natural/lifecycle PASS", "required": True},
                {"path": "build/w31-audio-async/run-araid1ng/gcc-skip-close.log", "role": "GCC negative control: expected FAIL line 125, exit 1", "required": True},
                {"path": "build/w31-audio-async/run-araid1ng/clang-skip-close.log", "role": "Clang negative control: expected FAIL line 125, exit 1", "required": True},
                {"path": "build/w31-audio-async/run-araid1ng/inputs.json", "role": "38-input SHA-256 manifest (byte-identical to run-i7t_0nvr)", "required": True},
                {"path": "build/w31-audio-async/run-araid1ng/gcc-command.json", "role": "exact GCC sanitizer compile command", "required": False},
                {"path": "build/w31-audio-async/run-araid1ng/clang-command.json", "role": "exact Clang sanitizer compile command", "required": False},
                {"path": "build/w31-audio-async/run-araid1ng/drift.json", "role": "source drift record (empty)", "required": False},
                {"path": "build/w31-audio-async/run-i7t_0nvr", "role": "report's originally recorded final run", "required": False},
                {"path": "build/root-media-verification-20261007/audio_async_lifecycle_test", "role": "root's 2026-10-07 registered-lane media build artifact (test-audio-async, gcc); availability + observed hash only — the run recorded no hash manifest, so no claim is anchored to this derived binary", "required": False},
                {"path": "build/root-media-verification-20261007/audio_async_skip_close.log", "role": "root's 2026-10-07 negative-control log: 'FAIL line 125: atomic_load(&p->active) == 0' — the published expected-fail evidence, availability only, never a lane failure", "required": False},
            ],
            "integration": "pending",
            "notes": (
                "Still pending: the async lifecycle fixture has no lane in "
                "the wave-29 freeze (its 121 rows contain no audio-async "
                "target), and it stays pending until root accepts aggregate "
                "freeze rows for it — READY text never flips it. Lane "
                "registration (Makefile test-audio-async{,-sanitize} + "
                "check_all.sh representatives, registered by w34-buildmedia-"
                "lanes, build rules now owned by w36-buildframe) and root's "
                "successful focused media build of 2026-10-07 "
                "(build/root-media-verification-20261007, indexed above as "
                "availability-only evidence incl. the published --skip-close "
                "expected-fail log) are provenance, not integration: that run "
                "recorded no immutable hash manifest, so no hash is invented "
                "for it. Linux "
                "host SDL-dummy evidence only: no physical device, no "
                "in-SDLDestroyAudioStream scheduling-position claim, no "
                "product startup/open-audio integration, no ordinal-import "
                "permission. Boot/canonical remains w36-combat (sole owner "
                "since wave 36); build rules w36-buildframe; Apple CMake "
                "w28-identity-repair."
            ),
        },
    ],
}


class ManifestError(ValueError):
    """The provided manifest is not a valid explicit acceptance selection."""


def _safe_rel(path: str) -> Path:
    p = Path(path)
    if p.is_absolute() or ".." in p.parts or not p.parts:
        raise ManifestError(f"unsafe manifest path: {path!r}")
    return p


def _file_sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 16), b""):
            digest.update(chunk)
    return digest.hexdigest()


def validate_manifest(manifest: object) -> list[dict]:
    """Reject anything that is not an explicit, root-contextualised selection."""
    if not isinstance(manifest, dict) or manifest.get("schema") != SCHEMA:
        raise ManifestError(f"manifest schema must be {SCHEMA!r}")
    entries = manifest.get("entries")
    if not isinstance(entries, list) or not entries:
        raise ManifestError("manifest must carry a non-empty 'entries' list")
    seen: set[str] = set()
    for entry in entries:
        if not isinstance(entry, dict):
            raise ManifestError("each entry must be an object")
        eid = entry.get("id")
        if not isinstance(eid, str) or not eid:
            raise ManifestError("entry missing string 'id'")
        if eid in seen:
            raise ManifestError(f"duplicate entry id: {eid}")
        seen.add(eid)
        if entry.get("accepted") is not True:
            raise ManifestError(f"{eid}: entry is not explicitly accepted ('accepted' must be true)")
        root_ctx = entry.get("root_context")
        if not isinstance(root_ctx, str) or not root_ctx.strip():
            raise ManifestError(f"{eid}: missing root_context (explicit root-verified context required)")
        if not isinstance(entry.get("report"), str) or not entry["report"].strip():
            raise ManifestError(f"{eid}: missing report path")
        if entry.get("integration") not in ("integrated", "pending"):
            raise ManifestError(f"{eid}: integration must be 'integrated' or 'pending'")
        for key in ("claims", "evidence", "facts"):
            if key in entry and not isinstance(entry[key], list):
                raise ManifestError(f"{eid}: {key!r} must be a list when present")
        for claim in entry.get("claims", []):
            if not isinstance(claim, dict) or not _is_sha256(claim.get("sha256")):
                raise ManifestError(f"{eid}: claim without 64-hex sha256")
            if not isinstance(claim.get("claim_source"), str) or not claim["claim_source"].strip():
                raise ManifestError(f"{eid}: claim missing claim_source provenance")
            _safe_rel(claim["path"])
        for ev in entry.get("evidence", []):
            if not isinstance(ev, dict) or not isinstance(ev.get("required"), bool):
                raise ManifestError(f"{eid}: evidence entries need a boolean 'required'")
            _safe_rel(ev["path"])
        for fact in entry.get("facts", []):
            if not isinstance(fact, dict) or not isinstance(fact.get("expect"), dict) or not fact["expect"]:
                raise ManifestError(f"{eid}: fact needs a non-empty 'expect' mapping")
            _safe_rel(fact["path"])
    return entries


def _check_claim(root: Path, claim: dict) -> dict:
    path = _safe_rel(claim["path"])
    out = {
        "path": str(path),
        "claim_sha256": claim["sha256"],
        "claim_source": claim["claim_source"],
    }
    if not (root / path).is_file():
        out["verdict"] = "missing"
        return out
    live = _file_sha256(root / path)
    out["live_sha256"] = live
    out["verdict"] = "match" if live == claim["sha256"] else "drift"
    return out


def _check_evidence(root: Path, ev: dict) -> dict:
    path = _safe_rel(ev["path"])
    target = root / path
    out = {
        "path": str(path),
        "role": ev.get("role", ""),
        "required": ev["required"],
        "present": target.exists(),
    }
    if target.is_file():
        out["observed_sha256"] = _file_sha256(target)
        out["claimed"] = False
    return out


def _check_fact(root: Path, fact: dict) -> dict:
    path = _safe_rel(fact["path"])
    out = {
        "path": str(path),
        "expect": fact["expect"],
        "claim_source": fact.get("claim_source", ""),
    }
    if not (root / path).is_file():
        out["verdict"] = "missing"
        return out
    try:
        with (root / path).open("r", encoding="utf-8") as fh:
            data = json.load(fh)
        rows = data[fact["list_key"]]
        if not isinstance(rows, list):
            raise KeyError(fact["list_key"])
    except (OSError, ValueError, KeyError, TypeError) as exc:
        out["verdict"] = "unreadable"
        out["error"] = f"{type(exc).__name__}: {exc}"
        return out
    counts: dict[str, int] = {}
    for row in rows:
        status = row.get(fact["status_key"]) if isinstance(row, dict) else None
        counts[str(status)] = counts.get(str(status), 0) + 1
    out["observed"] = counts
    out["verdict"] = (
        "match" if all(counts.get(str(k), 0) == v for k, v in fact["expect"].items()) else "drift"
    )
    return out


def index_entry(root: Path, entry: dict) -> dict:
    report = _safe_rel(entry["report"])
    report_path = root / report
    report_info: dict = {"path": str(report), "present": report_path.is_file()}
    if report_path.is_file():
        report_info["observed_sha256"] = _file_sha256(report_path)

    claims = [_check_claim(root, c) for c in entry.get("claims", [])]
    evidence = [_check_evidence(root, e) for e in entry.get("evidence", [])]
    facts = [_check_fact(root, f) for f in entry.get("facts", [])]

    report_missing = not report_info["present"]
    claim_drift = any(c["verdict"] == "drift" for c in claims)
    fact_drift = any(f["verdict"] == "drift" for f in facts)
    claim_missing = any(c["verdict"] == "missing" for c in claims)
    required_missing = any(e["required"] and not e["present"] for e in evidence)
    fact_missing = any(f["verdict"] in ("missing", "unreadable") for f in facts)

    if report_missing or required_missing or claim_missing or fact_missing:
        status = "missing_private"
    elif claim_drift or fact_drift:
        status = "current_drift"
    elif entry["integration"] == "pending":
        status = "pending_integration"
    else:
        status = "frozen"

    return {
        "id": entry["id"],
        "domain": entry["domain"],
        "title": entry.get("title", ""),
        "accepted": True,
        "root_context": entry["root_context"],
        "integration": entry["integration"],
        "notes": entry.get("notes", ""),
        "report": report_info,
        "claims": claims,
        "facts": facts,
        "evidence": evidence,
        "status": status,
    }


def git_head(root: Path) -> str | None:
    try:
        proc = subprocess.run(
            ["git", "rev-parse", "HEAD"], cwd=root,
            capture_output=True, text=True, timeout=20, check=True,
        )
        return proc.stdout.strip() or None
    except (OSError, subprocess.SubprocessError):
        return None


def build_index(root: Path, manifest: dict) -> dict:
    entries = [index_entry(root, e) for e in validate_manifest(manifest)]
    summary = {status: 0 for status in STATUSES}
    for entry in entries:
        summary[entry["status"]] += 1
    return {
        "schema": SCHEMA,
        "tool": TOOL,
        "generated_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "repo_root": str(root),
        "git_head": git_head(root),
        "selection": "explicit manifest only; READY text/recency/presence never imply acceptance",
        "entries": entries,
        "summary": summary,
        "limits": [
            "frozen results describe their recorded bytes only; current_drift means the live tree moved on, not that the frozen acceptance is revoked",
            "claim hashes come from report text or recorded observations (claim_source); unclaimed evidence is availability + observed hash only",
            "focused registered-lane runs that recorded no immutable hash manifest (e.g. root's build/root-media-verification-20261007) are indexed as availability-only evidence, never as claims and never as integration",
            "no percentage estimator, no completeness score, and no autodetection: only manifest-listed paths are opened",
            "counts touch a handful of explicitly listed files per entry, never a full-tree scan",
        ],
    }


def default_out_path() -> Path:
    stamp = time.strftime("%Y%m%dT%H%M%SZ", time.gmtime())
    rand = "".join(random.choice(string.ascii_lowercase + string.digits) for _ in range(6))
    return DEFAULT_OUT_PARENT / f"{stamp}-{rand}" / "index.json"


def write_json(path: Path, payload: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8") as fh:
        json.dump(payload, fh, indent=2, sort_keys=False)
        fh.write("\n")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Explicit acceptance index: hashes + evidence availability for selected fleet acceptance reports (read-only, private JSON out).",
    )
    parser.add_argument("--manifest", type=Path, default=None,
                        help="explicit replacement manifest JSON (default: embedded w36 selection: wave-29 freeze + carried acceptances, with root's focused media-lane run as availability-only evidence)")
    parser.add_argument("--out", type=Path, default=None,
                        help="exact output JSON path (default: unique run dir under build/w36-acceptance-media-evidence/)")
    parser.add_argument("--stdout", action="store_true", help="print JSON instead of writing any file")
    parser.add_argument("--check", action="store_true",
                        help="exit 0 iff every indexed entry is frozen/pending-free frozen; exit 3 otherwise")
    parser.add_argument("--print-manifest", action="store_true", help="dump the embedded manifest and exit")
    parser.add_argument("--repo-root", type=Path, default=Path("."), help="repository root (default: cwd)")
    args = parser.parse_args(argv)

    root = args.repo_root.resolve()
    if args.print_manifest:
        json.dump(DEFAULT_MANIFEST, sys.stdout, indent=2)
        sys.stdout.write("\n")
        return 0

    if args.manifest is None:
        manifest = DEFAULT_MANIFEST
    else:
        try:
            with args.manifest.open("r", encoding="utf-8") as fh:
                manifest = json.load(fh)
        except (OSError, ValueError) as exc:
            print(f"ERROR: cannot read manifest {args.manifest}: {exc}", file=sys.stderr)
            return 2

    try:
        payload = build_index(root, manifest)
    except ManifestError as exc:
        print(f"ERROR: invalid manifest: {exc}", file=sys.stderr)
        return 2

    text = json.dumps(payload, indent=2) + "\n"
    if args.stdout:
        sys.stdout.write(text)
    else:
        out = args.out if args.out is not None else default_out_path()
        out = out if out.is_absolute() else root / out
        write_json(out, payload)
        print(f"acceptance index: {len(payload['entries'])} entries -> {out}")
        for entry in payload["entries"]:
            print(f"  {entry['status']:<20} {entry['domain']:<12} {entry['id']}")

    if args.check:
        bad = [e["id"] for e in payload["entries"] if e["status"] != "frozen"]
        if bad:
            print(f"CHECK: non-frozen entries: {', '.join(bad)}", file=sys.stderr)
            return 3
        print("CHECK: all entries frozen", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
