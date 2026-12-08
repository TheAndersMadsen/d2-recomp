# w23-save-doccounts status

STATUS: done — w21-save-package-review objection #1 (stale 113 vs 199
baseline docs) resolved in the two owned docs by documentation-only edits.
No suites re-run, no runtime edits, no git writes.

Task: per docs/FLEET_WAVE23.md. Read FLEET.md, fleet README, wave-23
roster, plus the published w20-save-strict / w20-save-integration-check /
w21-save-policy-check statuses and records (SAVE_PACKAGE_REVIEW.md,
SAVE_POLICY_VERIFICATION.md, D2S_114B_TABLE_MANIFEST.md) in full. Checked
paths and counts against the stable tests' retained evidence; did NOT
re-run any compiler suite (brief: no repeat suites).

## Changes (docs only)

- `docs/reversing/D2S_ITEMDB.md` — the "Isolated verification" observed
  paragraph no longer prints the stale unqualified 113. Current runnable
  expectation: unit **119** / integration+sanitize **139** / baseline
  **199** (199 = 113 inherited + 86 policy, the stable w20
  `d2r_d2s_parse_ex` suite), with retained run dirs cited. **113** remains
  clearly attributed to the old w17 snapshot (pre-policy core, frozen runs
  `run-20261007T200022-351258` gcc / `run-20261007T200027-351538` clang).
  The wave-20 bullet "provenance has not been established" now carries a
  dated wave-22 update pointing at `D2S_114B_TABLE_MANIFEST.md`: the same
  five table bytes are byte-identical members of the installer's
  `Common\patch_d2.mpq`, whose `PC\Game.exe` is byte-identical to the
  local target `priv/game/1.14b/PC/Game.exe` — with w22's own limits kept
  verbatim (no complete-installation, runtime-integration, or publisher-
  authenticity claim). 119/139 integration claims retained unchanged.
- `docs/fleet/SAVE_ITEMDB_VERIFICATION.md` — already revision 2 (contract
  table pins baseline 199; revision 1 = 119/139/139/113 kept as clearly
  historical w17 snapshot). Left byte-identical except a Limits note:
  the wave-22 provenance bound is metadata only, runtime enforcement is
  unimplemented, these lanes still compile authored fixtures only, and no
  retail-authenticity or real-save acceptance claim is made.

## Last verified results (my checks, 2026-10-07, all read-only)

Retained evidence transcripts (grep, not re-executed) match every count
the docs now state:

```text
rev1 gcc T200022 / clang T200027 : 119 / 139 / 139 / 113   (historical, pinned w17 core)
rev2 gcc T200811 / clang T200815 : 119 / 139 / 139 / 199 + "Frozen source drift: 0" (current)
drift rerun T200406              : "COUNT FAIL (baseline): got d2s_test 199 checks, 0 failures; want d2s_test 113 checks, 0"
w20-save-strict j6npocl0         : 199 / 199 / 139 / 139 / 119 + "Frozen source drift: 0"
```

Live tree still matches the revision-2 pinned hashes byte for byte
(`d2s.c` 4f58604d…, `d2s.h` d194ab8a…, `d2s_test.c` c0aa349f…,
`d2s_itemdb.h` 7c6e5a76…, `d2s_itemdb.c` 7bf23d3f…,
`d2s_itemdb_test.c` cfb501ba…), and the stable runner
`tests/astra_wave20/save_itemdb_verify.py` pins exactly 119/139/139/199.
All 14 cited evidence paths (build run dirs, runners, w22 manifest doc +
metadata JSON) exist. `python3 tools/repo_guard.py tree` → clean.

## READY TO COMMIT

- docs/reversing/D2S_ITEMDB.md
- docs/fleet/SAVE_ITEMDB_VERIFICATION.md
- docs/fleet/status/w23-save-doccounts.md
- docs/fleet/outbox/w23-save-doccounts.md

Verify commands (root, seconds, no builds, no git writes):

```sh
python3 tools/repo_guard.py tree                       # must stay clean
grep -n "199\|113" docs/reversing/D2S_ITEMDB.md | head # 199 current, 113 historical-only
grep -n "baseline" docs/fleet/SAVE_ITEMDB_VERIFICATION.md | head
for p in build/w20-save-integration-check/run-20261007T200811-364891 \
         build/w20-save-integration-check/run-20261007T200022-351258 \
         build/w20-save-strict/run-j6npocl0 \
         tests/astra_wave20/save_itemdb_verify.py \
         docs/reversing/D2S_114B_TABLE_MANIFEST.md \
         metadata/assets/d2s_114b_tables.json ; do test -e "$p" && echo "OK $p"; done
sha256sum runtime/src/d2s.c runtime/include/d2r/d2s.h runtime/src/d2s_test.c \
  runtime/src/d2s_itemdb.c runtime/src/d2s_itemdb_test.c runtime/include/d2r/d2s_itemdb.h
# compare with the pinned inputs.sha256 quoted in SAVE_ITEMDB_VERIFICATION.md
```

Full first-use command + output transcript is in my report; the path/hashes
loop above re-derives it.

## Limits

Documentation only: no suite re-run (stable published results reused as
evidence), no compiler execution, no runtime/test/Makefile edits, no
manifest regeneration (w20-manifest-roster), no git writes, no
delegation/installs/schedules, writes limited to my four owned files. No
retail-authenticity claim (w22 explicitly withholds it), no real user save
read or written, no real-save acceptance claim, no app save-import
integration claim. No boot/worldframe claim — current native menu/hero/
save frontier and the 15/46 reviewed targets are others' results; w22
world-unit owns boot exclusively; no guest-resume/Apple-launch/multiplayer
claim. The 335-byte initial-save limit and 765-byte minimum are unchanged.
Evidence directories are gitignored; inherited dirt preserved.
