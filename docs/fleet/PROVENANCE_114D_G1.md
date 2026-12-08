# PROVENANCE_114D_G1 — gap G1 closed: clean 1.14d re-extraction

Status: COMPLETE, 2026-10-15, `t3/configure-recurring-scheduler-tick`
(starting `27f8b2c0`). Executes the G1 unblock action from
[PROVENANCE_114D.md](PROVENANCE_114D.md) §5: re-run `tools/intake.py` with
the current fixed reader from the external `LODPatch_114d.exe`, keep
`INTAKE_REPORT.json`, byte-compare every member against the retained
candidate, machine-validate every excel txt member. Tooling:
`tools/fleet/g1_verify.py` over the clean-room `tools/mpq.py` reader.
Lane bounds: nothing booted; `build/` untouched (read-only over
`build/w82-run3`); the only writes were the fresh destination
`priv/game/1.14d/reextract-2026-10-15/` (~2 GB, `priv/` confirmed
writable) and this doc + TSVs.

**Verdict: G1 CLOSED.** The fresh layer serves **no corrupt members**:
all 1,227 members' bytes are accounted to a hash-verified source (patcher
full payload, 1.14b patch layer, or search-order data-MPQ source), and all
87 excel txt members pass mechanical row/cell validation (86 clean + 1
retail-shaped short final row carried by the patcher itself). What G1 does
NOT change: 46 targets carry pre-delta full-payload bytes and 164 carry
1.14b bytes across skipped BNUpdate deltas (G2, still open), and retail
authenticity still rests on the patcher-embedded payload chain, not an
independent 1.14d reference hash (G3, still open).

## 1. Inputs (hash-pinned this run)

| Artifact | SHA-256 | Size | Check |
|---|---|---|---|
| `LODPatch_114d.exe` (pack, external) | `5ee5b6f09c33…d6434d` | 6,343,200 | == audit pin (P1 MATCH) |
| `D2Patch_114d.exe` (pack, external) | `eea16f314fc7…e9e07d1` | 10,671,384 | == audit pin (P1 MATCH) |
| retained candidate `priv/game/1.14d/patch_d2.mpq` | `918ab73631e9…cc0c10f` | 24,695,068 | == MANIFEST/audit |
| **fresh** `…/reextract-2026-10-15/patch_d2.mpq` | `410e37ac015e…1ab6971` | 24,682,927 | see §2 |
| baseline 1.14b patch (impl-walkfix/run1 sandbox copy) | `81470b762c49…688ddc` | 3,915,305 | == audit pin |
| fresh `Game.exe` | `631066c1649c…89adaaf` | 3,618,792 | == retained == MANIFEST (LoD full payload, LoD:L210) |

Reproduction anchor: the fresh archive's `410e37ac…` / 24,682,927 B is
**byte-identical to the historical wave-4 rebuild** recorded in
[D2S_TABLE_PROVENANCE.md](D2S_TABLE_PROVENANCE.md)
(`build/claude-wave4/asset_view/intake/patch_d2.mpq`, since deleted) —
two intake builds in different eras produced the same bytes, so the
current pipeline is deterministic and agrees with that earlier artifact.

`INTAKE_REPORT.json` is kept this time (570,924 B): status `incomplete`
(expected — delta decoder unimplemented), stats: 1,140 full steps won,
228 delta steps skipped (181 source-identified, 47 source-not-found),
164 fallback-base targets, 0 missing payloads, 0 unresolved, **0
problems** (no corrupt control lines — see §3).

## 2. Before/after member deltas (fresh vs retained)

Census (class vs the 1.14b baseline `81470b76…`):

| | retained `918ab736…` | fresh `410e37ac…` |
|---|---|---|
| members | 1,223 (1,186 named + 37 unnamed) | 1,227 (1,190 named + 37 unnamed) |
| `114B-IDENTICAL` | 138 | **246** |
| `REBUILD-ONLY` | 1,085 | **981** |

Per-name comparison (full table:
[PROVENANCE_114D_G1_members.tsv](PROVENANCE_114D_G1_members.tsv)):

- **1,027 SAME**, **157 CHANGED** (dc6 64, other 48, excel-txt 29, tbl 9,
  cof 5, dcc 2) — every changed member's fresh bytes are proven patcher or
  1.14b bytes (§4 R1); the retained bytes of the corrupt ones match no
  verified source (retained excel: 29/87 `unverified-source`).
- **2 ONLY-RETAINED** are garbage names that no longer exist:
  `data\globata\global\chars\DZ\LA\DZLALITTN2HT.dcc`,
  `dataglobal\chars\DZ\S2\DZS2MEDNU2HS.dcc`. Their content hashes exist
  unchanged in the fresh archive under the correct names.
- **6 ONLY-FRESH**: the two renamed members above plus 4 recovered
  targets (`AIRAMEDTN2HS.dcc`, `DZRHHALNUSTF.dcc`, `DZRHHALTNSTF.dcc`,
  `DZS2MEDNU1HT.dcc`) — all four are R1 `FULL` (re-derived from patcher
  full payloads).
- Unnamed blocks 37 = 37; 23 content hashes common, 14 swapped on each
  side (the shadowed twins of changed members).
- Loose files: `Game.exe` unchanged; `binkw32.dll`, `ijl11.dll`,
  `SmackW32.dll`, `SystemSurvey.exe`, `BlizzardError.exe`,
  `BNUpdate.exe`, `Patch.txt` all changed — the retained bytes match no
  patcher member, the fresh bytes do (`BNUpdate.exe` `4c720560…` ==
  LoD patcher member; `Patch.txt` 102,646 B `322b26af…` == LoD patcher
  member; the retained tree's `Patch.txt` was classic's 90,627 B). The
  retained corruption therefore extended to 7 of 8 loose patch outputs
  (`Game.exe` excepted — it was independently corrected via the native
  reader, per mpq-notes). Data MPQs, `Diablo II.exe`, `D2.LNG`,
  `Files/*`: byte-identical.

### The wave-21 finding, re-derived and healed

The wave-21 raw-offset method (seek to the block's absolute offset, read
`csize` bytes, hash — no codec path) reproduces wave-21's numbers on the
retained archive exactly, and shows the fresh archive carries the **same
physical layout with the same sizes and healed bytes**:

| member | block | abs offset | size | retained sha | fresh sha |
|---|---|---|---|---|---|
| `data\GLOBAL\Excel\armor.txt` | 11 | 1,065,748 | 76,370 | `5477308b…` (SUSPECT, ragged L74:158, L164:166) | `d8a4827d…` (OK, 204×164 — the wave-21 "good shadow" bytes) |
| `data\GLOBAL\Excel\weapons.txt` | 16 | 2,016,078 | 118,029 | `49fd3b01…` (SUSPECT, ragged L148/L149/L160/L204/L205) | `05a938e3…` (OK, 308×166 — the wave-21 "good shadow" bytes) |

## 3. The stale-reader account, sharpened

mpq-notes recorded the classic `patch.lst` as "corrupted in the source
archive at three lines (byte-overlaps from the repack)". This run
**supersedes that**: the source archive's `patch.lst` is intact — today's
extraction shows clean 3-field lines at L132, L523/L524, L652, and the
fresh intake logs **0 problems** (vs the old run's corrupt-line drops).
The "corruption" was in the stale reader's *extraction of patch.lst
itself*; the garbage target names above are its fingerprints in the
retained archive. Consequences, all now resolved: 4 patch.lst targets
recovered (full payloads re-derived), 2 members renamed to their correct
paths, and the wrong-payload assignments unwound (`AIS1MEDNUBOW.dcc`
4,824→293 B, `DZLALITTN2HS.dcc` 13,718→905 B — fresh sizes match the
patcher's flats).

## 4. Validation matrix (why "no corrupt members" is earned)

All stages machine-checked by `tools/fleet/g1_verify.py` (34 s,
rerunnable; verdict `PASS`, exit 0):

| # | Check | Result |
|---|---|---|
| P1 | Patcher EXE SHA-256 vs audit pins | LoD + classic MATCH |
| P2 | `(attributes)` CRC32 of every patcher-MPQ member (Blizzard's own integrity table, verified by the current reader) | LoD **224/224 OK**, classic **1,162/1,162 OK**; the only BAD is `(signature)` in both (blanked-signature artifact, expected); `(attributes)` itself is the ABSENT self-reference |
| R1 | Every patch.lst target's final bytes re-derived & classified | 1,232 = **1,022 FULL** (winning flat re-extracted + unwrapped now, hash == report == fresh archive/dest file) + **46 CARRIED_FULL** (== last full payload, later delta skipped) + **164 CARRIED_BASE** (49 == 1.14b patch-layer member; 115 == search-order source, replay-verified: 111 `d2exp.mpq`, 4 `d2data.mpq`) + **0 UNEXPLAINED**, 0 re-derivation mismatches |
| C1 | Fresh vs retained member table | §2; zero members in the fresh archive with unexplained bytes |
| E1 | Mechanical excel txt validation, both archives (NULs, bare LF, trailing CRLF, cp1252 decode, header width, ragged rows) | fresh: **86 OK + 1 RETAIL-SHAPE**, 0 CORRUPT/SUSPECT; retained: 60 OK + **27 SUSPECT** (the stale-reader corruption was never bounded to armor/weapons — monstats 19 ragged rows, Sounds 32, TreasureClass 7, objects 7, skills 8, Missiles 5, weapons 5, LvlPrest 9, …); full matrix in [PROVENANCE_114D_G1_excel_validation.tsv](PROVENANCE_114D_G1_excel_validation.tsv) |

Fresh excel sources: 63 patcher-full + 16 1.14b-layer + 8 search-order
(all hash-accounted). The one flagged fresh member,
`data\GLOBAL\Excel\TreasureClass.txt`, has a short final row
(L721 `Izual (H)`, 15 cells vs 28 columns) — its bytes are
**byte-identical to the classic patcher's full payload** (69,635 B,
result_size match, P2-CRC-verified block), so the short row is a retail
data property of what BNUpdate ships, not an extraction defect (the
retained copy of this same member was a *different*, 7-ragged-row corrupt
extract — one more stale-reader casualty now healed).

Verdict semantics: `CORRUPT` = NUL/decode failure (mechanical truncation
signatures); `SUSPECT` = ragged rows with no hash-verified source;
`RETAIL-SHAPE` = ragged rows but bytes == patcher full payload or 1.14b
layer; `OK` = rectangular (rows × header columns).

## 5. Evidence files & reproduction

Fresh destination (ignored `priv/`, kept):
`priv/game/1.14d/reextract-2026-10-15/` — full candidate tree,
`INTAKE_REPORT.json` (per-target provenance and step histories),
`MANIFEST.txt`, and `verify/` (`g1_report.json`, `g1_members.tsv`,
`g1_excel_validation.tsv`). Committed summaries:
[PROVENANCE_114D_G1_members.tsv](PROVENANCE_114D_G1_members.tsv)
(1,192 rows) and
[PROVENANCE_114D_G1_excel_validation.tsv](PROVENANCE_114D_G1_excel_validation.tsv)
(174 rows).

```sh
# re-extract (~30 s, ~2 GB):
python3 tools/intake.py "$PACK" priv/game/1.14d/reextract-2026-10-15
# verify (~35 s):
python3 tools/fleet/g1_verify.py --pack "$PACK" \
    --dest priv/game/1.14d/reextract-2026-10-15 \
    --retained priv/game/1.14d/patch_d2.mpq \
    --baseline "build/impl-walkfix/run1/sandbox/entry/Diablo II/patch_d2.mpq"
python3 tools/repo_guard.py tree
```

The retained candidate `priv/game/1.14d/patch_d2.mpq` was **not**
modified or deleted (read-only this lane); the audit's V2 findings remain
accurate *for that archive*. Any future consumer of 1.14d patched data
should re-point at the fresh destination, subject to the G2 caveat below.

## 6. Boundary: what stays open

- **G2 (unchanged)**: 228 delta steps remain skipped (decoder unfinished).
  In the fresh archive this leaves 46 `CARRIED_FULL` targets whose bytes
  are proven patcher full payloads but may be superseded by an undecoded
  1.14d delta, and 164 `CARRIED_BASE` targets carrying 1.14b bytes for
  the same reason. `REBUILD-ONLY` (no 1.14b match, no full payload) is
  still 981 members by content class — none of them corrupt, none of them
  proven retail-final either. G2(a) (BSDIFF-style operand decode) or
  G2(b) (independent retail patch MPQ) would close that.
- **G3 (unchanged)**: no independent retail 1.14d reference hash; the
  fresh tree inherits the candidate chain (patcher bytes, verified
  internally by `(attributes)` CRCs, not externally).
- **G4–G7 (unchanged)**: Ghidra export, 1.14d boot profile, import
  preflight, manifest drift. Note for G5/G7: the fresh destination now
  provides a complete `MANIFEST.txt` + `INTAKE_REPORT.json` pair that a
  1.14d install profile can pin directly.
