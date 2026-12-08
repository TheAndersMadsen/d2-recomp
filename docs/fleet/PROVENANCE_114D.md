# PROVENANCE_114D — 1.14d patched-data provenance audit (milestone-2 gate)

Status: COMPLETE (audit lane), 2026-10-15, starting revision
`142e8f78` line of `t3/configure-recurring-scheduler-tick`. Read-only over
`build/` and `priv/`; no run boots, no lane writes, no extraction into the
tree. This closes the audit RECOMP_STATE flags as "complete patched-data
provenance remains unverified" for the 1.14d target. Tooling:
`tools/fleet/provenance_114d.py` over the clean-room `tools/mpq.py` reader
(there is no hd5 tool in-tree; `mpq.py` covers everything found).
Full member hash table: `PROVENANCE_114D_patch_members.tsv` (1,223 rows,
committed snapshot; regenerate with the tool).

## 1. Verdict table

Classes: **VERIFIED** (hash + consumer mapped), **PRESENT-UNMAPPED**
(bytes present and hashed, but a required mapping/cross-check is missing),
**MISSING**.

| # | Artifact | Verdict | Notes |
|---|---|---|---|
| V1 | `priv/game/1.14d/Game.exe` (3,618,792 B, `631066c1…`) | **PRESENT-UNMAPPED** | Hash verified against its own `MANIFEST.txt` row and `priv/manifest.json` (rechecked this audit). Consumer mapped: the `gameexe114d*` + `animdata-w1` corpus families and the 1.14b↔1.14d version map all pin it. NOT VERIFIED as retail: it is a **corrected reconstruction** (MANIFEST header says so; `priv/manifest.json` records the prior `f860b412…` entry as a corrected bookkeeping error). Extraction fidelity is proven (on-disk bytes == `LODPatch_114d.exe` embedded full payload minus the 24-byte BNUpdate prefix, byte-exact); **retail authenticity has no independent reference hash on this machine**. |
| V2 | `priv/game/1.14d/patch_d2.mpq` (24,695,068 B, `918ab736…`) completeness vs the known 1.14d file list | **PRESENT-UNMAPPED** | Every member hashed (§3). Membership = the 1,222 patch.lst MPQ finals recorded by the intake (1,228 targets − 6 loose) — but the archive is a **local REBUILD**, not a retail artifact: all members `EXISTS\|SINGLE_UNIT` stored (retail 1.14d patch members are `EXISTS\|ENCRYPTED\|KEY_ADJUSTED\|COMPRESS`); no `(attributes)`, no `(signature)`; **the live layer serves corrupt members** (armor.txt/weapons.txt proven malformed; corrected copies sit shadowed); 138 members are byte-identical to the 1.14b patch layer; 36 name-collision duplicate blocks. `INTAKE_REPORT.json` is deleted; `patch.lst` exists only inside the external patcher EXEs. |
| V3 | d2data/d2char/d2exp consistency across the sandboxes we keep | **VERIFIED** (as 1.14b base data) | `impl-walkfix/run1`, `live-input-resume/run1`, `impl-actexit/run11`: d2char `8b6a08d3…`, d2data `99e53768…`, d2exp `04e35bff…` byte-identical across all three and equal to the `priv/game/1.14d/MANIFEST.txt` rows (which are the **1.14b installers' files**). Every sandbox's patch layer is the 1.14b `81470b76…` (4/4 sandboxes hashed). `w82-run3/run58` observed with patch `81470b76…` at audit start; its sandbox was removed externally mid-audit. Consistency VERIFIED; the bytes are NOT 1.14d patched data — that is the milestone gap, not an inconsistency. |
| V4 | Corpus binary provenance (7,827 rows) | **VERIFIED** (as documented; private inputs unmanifested) | The corpus pins 21 PEs, documented per family in `CANONICAL_CORPUS_REPORT.md`: 20 DLL-era modules = **1.14b base-install bytes** (13 verified unpatched carryovers in 1.14d, intake-verified "twenty-one DLLs wide"; D2Multi has zero 1.14d patch.lst targets), Game.exe = `631066c1…` 1.14d (`GAMEEXE_CORPUS.md`, `ANIMDATA_CONSUMER_DIFFTEST.md` — used the on-disk bytes, stale `f860b412…` flagged). The difftest harness's default chain (`tools/recomp/difftest/README.md`) separately pins `priv/game/1.14b/PC/Game.exe` + `game114b_pcode.jsonl`. Limits: the frozen corpus inputs under `build/` are deleted; provenance rests on the reports (suite-asserted), and `priv/game/1.14b/` has no preserved tree manifest. |

Supporting artifacts (not separate verdict rows): `D2.LNG` `443b06d9…`
(locale provenance open per `BOOT_INVENTORY_RESUME.md` §4);
`Diablo II.exe` `84ff0fb3…` byte-identical in both trees, not on the boot
path; `priv/manifest.json` 261 rows of which 225 files are deleted from
disk and the `BNUpdate.exe` row (`1324b8d2…`) is stale vs disk
(`6236e430…` = `MANIFEST.txt`).

## 2. 1.14d data-source inventory (this machine + repo)

| Source | Path | Identity | Role |
|---|---|---|---|
| 1.14d candidate tree | `priv/game/1.14d/` | `MANIFEST.txt` (self-declared: "complete patched-data provenance remains unverified") | The product-target tree. Game.exe + patch_d2.mpq = 1.14d-specific; the 10 base MPQs are the 1.14b installers' files (the 1.14d patch only rebuilds patch_d2.mpq). |
| LoD 1.14d patcher (PRIMARY) | `/data/d2-recomp-priv/pack/Diablo.II.Lord.Of.Destruction.v1.14d.Patch/LODPatch_114d.exe` | `5ee5b6f0…` | Contains the retail-layout embedded 1.14d patch MPQ (members `0x80030200`). The only retail 1.14d patch source on this machine. `prepatch.log` shows a real 2019 BNUpdate run. |
| Classic 1.14d patcher | `…/pack/Diablo.II.v1.14d.Patch/D2Patch_114d.exe` | `eea16f31…` | Classic-side patcher; classic patch.lst corrupted in 3 lines (mpq-notes). |
| 1.14b installers | `…/pack/Diablo.II.Lord.Of.Destruction.v1.14b/Installer Tome.mpq` | `8f8613c4…` | Pins `PC\Game.exe` `0680e266…` and `Common\patch_d2.mpq` `81470b76…` (the 1.14b patch layer every recorded boot installs; `run_boot.py PATCH_D2_114B`). |
| 1.14b boot tree | `priv/game/1.14b/` (PC, PC-100x DLL-era, MAC, Files) | no preserved tree manifest (BOOT_INVENTORY_RESUME gap #1) | Boot evidence target (`0680e266…`) + the corpus's 20 DLL PEs. |
| Boot sandboxes | `build/impl-walkfix/run1`, `build/live-input-resume/run1`, `build/impl-actexit/run{1..11}` (+stage1), `build/w82-run3/run58` (removed mid-audit) | patch `81470b76…` everywhere; base MPQs ≡ priv rows (V3) | Reflink clones; guest writes cannot reach priv/. |
| Rebuilt 1.14d patch variants (historical) | `build/claude-wave4/asset_view/intake/patch_d2.mpq` `410e37ac…` (deleted); `build/drlg-harness/installer-patch_d2.mpq` `81470b76…` (deleted) | D2S_TABLE_PROVENANCE.md | At least two earlier rebuilds existed and differed; only the priv `918ab736…` candidate survives. |
| 1.00-era reference ROM | `build/research/diablored/extracted/rom/` (incl. `Patch_D2.mpq` `d632564e…`, 209 members, no listfile) | reference corpus only | DLL-era (pre-1.14) patch layer; NOT 1.14d. |
| 1.14d Ghidra export | `build/ghidra/game114d_{meta,pcode}.jsonl` | **MISSING** (deleted with all of `build/ghidra/`) | `VERSION_MAP.md` inputs; must be re-exported for any 1.14d lift work. |
| Assembled 1.14b boot install | `build/boot-lead/install-1.14b/` | **MISSING** (deleted) | Reassemblable by `run_boot.py --install-data auto` from priv/ + the pack tome (digest-pinned). |
| Intake report | `INTAKE_REPORT.json` | **MISSING** (searched priv/ + build/) | Was the per-target provenance record for the candidate tree; mpq-notes preserves its summary numbers only. |

Tracked 1.14d binaries in git: none (repo_guard policy forbids Blizzard
bytes; `docs/` and `metadata/` carry hashes and manifests only).

## 3. patch_d2.mpq (1.14d candidate) — census, corruption finding, consumers

Run: `python3 tools/fleet/provenance_114d.py` (baseline = the retained
1.14b patch `81470b76…`). Summary:

- **1,223 members** (1,186 name-reachable + 37 unnamed = 36 shadowed data
  blocks + the listfile). All `EXISTS|SINGLE_UNIT` stored — the intake
  writer's fingerprint; the retail 1.14d patch layout is
  `EXISTS|ENCRYPTED|KEY_ADJUSTED|COMPRESS` (mpq-notes). Header v1 at
  0x200; no `(attributes)`, no `(signature)` — no internal integrity
  table to verify against.
- **Content classes**: `114B-IDENTICAL` **138** (bytes also present in the
  1.14b patch layer — the delta-terminal carryover class; mpq-notes
  recorded 167 delta-terminal targets keeping 1.14b content),
  `REBUILD-ONLY` **1,085** (no 1.14b match — for none of these can this
  machine prove retail-1.14d bytes; the delta decoder was never finished).
- **Categories** (consumer mapping): excel-txt **87**, dcc **679**,
  dc6 **171**, other **211**, cof **27**, tbl **9**, unnamed **37**,
  animdata **1** (`data\global\AnimData.D2` `36cb704b…`), marker **1**
  (`data\IAmExpansion` `668e64ab…`, `114B-IDENTICAL`).

### Consumers, mapped

| Member class | Consumer today | Consumer at 1.14d milestone |
|---|---|---|
| excel-txt (87, e.g. ItemStatCost `f37cad58…`, armor `5477308b…`, weapons `49fd3b01…`) | **None** — no boot installs this archive; the D2S five-table lanes deliberately read the 1.14b layer (`D2S_114B_TABLE_MANIFEST.md`); `tools/txt_census.py` read the 1.14b patch's 62 revert-named excel tables (incl. the row-2 `Expansion` marker rows) | The guest table loader at boot — this is precisely the patched-data layer milestone 2 must re-point to |
| tbl (9 = `data\LOCAL\LNG\<lang>\patchstring.tbl`; ENG `66532d27…`) | UI strings for the LNG/font lane read ENG `*.tbl` from the **1.14b** layer today (`LNG_READER.md`) | Same, patched-string layer |
| dcc/dc6/cof (877), AnimData.D2 | Asset-IO lanes (asset census/sweeps) read the 1.14b/base layers | Guest asset IO at boot |
| `data\IAmExpansion` | — | Expansion flag the engine checks |

### The corruption finding (blocks re-pointing TODAY)

Wave-21 (`D2S_TABLE_PROVENANCE.md`) proved the live `armor.txt` /
`weapons.txt` malformed; this audit re-verified its numbers exactly
(armor block 11 @ absolute 0x104114 = 1,065,748, 76,370 B,
`5477308b…`, ragged rows 74/164; weapons block 16, 118,029 B,
`49fd3b01…`, 5 ragged rows) and found the mechanism:

- The listfile carries **36 case-variant duplicate names**
  (`data\GLOBAL\Excel\X.txt` AND `data\global\excel\X.txt`). MPQ name
  hashing is case-insensitive, so both resolve to the first hash entry;
  the second physical copy of each pair is **shadowed** (unnamed).
- For armor/weapons the LIVE copy is the corrupt extract while the
  SHADOWED same-size copy is **well-formed AND byte-identical to the
  1.14b patch content** (armor shadow `d8a4827d…`, 204 lines × 164 cols,
  0 ragged; weapons shadow `05a938e3…`, 308 lines × 166, 0 ragged).
  I.e. the good bytes in the archive are 1.14b's; the retail 1.14d
  content of those two members is present in **neither** copy.
- Pairing across all 36: 12 × (shadow=1.14b bytes, live=rebuild-only),
  11 × (shadow=1.14b, live=1.14b), 13 × (both rebuild-only).

The stale-reader account (mpq-notes: pre-correction partial-word tail
bug; "other assembled patch members from the old reader require fresh
comparison or rebuilding") fits: the corrupt live layer is a stale
first-pass extraction, never re-derived. Nothing bounds the corruption to
those two members — the other 1,085 rebuild-only members are unproven.

## 4. Which version did the 7,827-row corpus run against?

Not a single version, and — relevant here — **no corpus row consumed MPQ
data at all**: the corpus is code-only (PE images vs lifted C).

- 20 module families: 1.14b base-install DLL-era PEs (13 of them
  intake-verified as unpatched carryovers in 1.14d — the corpus does not
  distinguish 1.14b vs 1.14d for those modules because the bytes are the
  same).
- `gameexe114d*` (24+26+74+96×3+96+96 rows) + `gameexe-gated` (102) +
  `animdata-w1` (22): **Game.exe 1.14d `631066c1…`** — the same corrected
  candidate as V1. The corpus therefore inherits the authenticity caveat
  of V1, not of the boot image.
- The difftest harness's default input chain (its README) is 1.14b
  (`priv/game/1.14b/PC/Game.exe` + `game114b_pcode.jsonl`, both build/
  copies now deleted); the canonical corpus rows cite their own per-family
  reports instead.

## 5. Exact gaps blocking re-pointing boot evidence at 1.14d

| # | Gap | Unblock action |
|---|---|---|
| G1 | The candidate patch's live layer serves **corrupt members** (armor/weapons proven; the rest unproven — stale-reader extraction, never re-derived) | Re-run `tools/intake.py` with the current fixed reader from the external `LODPatch_114d.exe` (`5ee5b6f0…`) into a fresh destination; keep `INTAKE_REPORT.json`; byte-compare every re-extracted full payload against the retained candidate's members; machine-validate every excel txt member (row/cell shape, as wave-21 did) before accepting |
| G2 | **138 members are 1.14b bytes** and 1,085 are unproven vs retail (delta decoder unfinished: 228 delta steps skipped, 6 unresolved at intake) | **CLOSED via (a)** 2026-10-15 — [PROVENANCE_114D_G2.md](PROVENANCE_114D_G2.md): the BNUpdate delta program decoder (`tools/mpq.py bsdelta_apply`, recovered from BNUpdate.exe's own apply code; interpreter 2 corrected to the signed initial addend, differentiation buffer pinned to src_size per 0x407433) + the delta pass (`tools/fleet/g2_delta.py`): 165/228 steps applied, 0 failures, 63 inapplicable (unshipped source versions / alternative chains); all 1,232 targets proven — 164 delta-terminal: 160 decoded == stored bytes (proven), 4 healed (decoded bytes in `priv/game/1.14d/delta-2026-10-15/decoded/`); oracle: re-derives the wave-21 known-good armor/weapons bytes + 112/112 externally-known retail pairs byte-exact. Residual: G3 (no independent retail hash) |
| G3 | `Game.exe` 1.14d has **no independent retail reference hash** (corrected candidate; the `f860b412…` incident shows the bookkeeping risk) | **CLOSED via** 2026-10-15 — [PROVENANCE_114D_G3.md](PROVENANCE_114D_G3.md): `631066c1…` pinned retail by independent evidence — pvpgn.pro CDN `Game.exe` **byte-identical** (`cmp`, 3,618,792 B); Authenticode Blizzard/DigiCert signature verified OK (GridinSoft record + the IgorKonovalov project's own check on a separately acquired copy); Hybrid Analysis indexes the exact SHA-256/MD5/SHA-1 triple; Blizzard's still-live FTP serves `LODPatch_114d.exe` byte-identical to the pack copy with ETag == ModDB == archive.org MD5 (`8f8e7896…`), closing the origin→pack→embedded-payload→Game.exe chain end-to-end. Stale `f860b412…` has zero external references. **Corroborated by a second, independent lane** (same day; full evidence table in the linked doc): D2VersionChanger's public `VersionChanger/LoD/1.14d/Game.exe` byte-identical to the candidate (SHA-256/MD5/SHA-1 = `631066c1…`/`2b3600c1…`/`af0ea93d…`, 3,618,792 B), installer additionally equal to Wayback's 2017 capture of Blizzard's own FTP bytes (content-digest invariant 2017→2025) and to Lutris's install-enforced SHA-256 — disjoint sources, identical verdict. Side note: the "1.00-era ROM" `Patch_D2.mpq` `d632564e…` is externally the 1.14-line installed LoD patch layer (G3 doc §5, reclassification follow-up proposed). |
| G4 | The **1.14d Ghidra export is deleted** (`build/ghidra/game114d_*`; 1.14b export likewise) | Re-run the documented headless export (`docs/reversing/PIPELINE.md`, `-k game114d`) before any 1.14d lift, version-map regeneration, or corpus re-derivation |
| G5 | No boot install profile for 1.14d (`build/boot-lead/install-1.14b` deleted; `run_boot.py` hard-pins the 1.14b patch `81470b76…`) | After G1–G3: add a 1.14d profile to `prepare_install()` (base MPQs + candidate patch_d2 + 1.14d Game.exe guest image) with its own digest-pinned manifest; keep the 1.14b profile intact |
| G6 | Import preflight/contracts are scoped to the 1.14b image (334/334) | Re-derive `required_imports.txt` + win32 contracts against the 1.14d PE and re-run preflight (expect deltas: GAMEEXE_CORPUS already saw 3 IJL11 name-vs-ordinal IAT label diffs) |
| G7 | Provenance bookkeeping drift: `priv/manifest.json` has 225/261 rows whose files no longer exist and one stale hash row (BNUpdate `1324b8d2…` vs disk `6236e430…`); `priv/game/1.14b/` has no tree manifest | Regenerate/annotate the manifests against disk (the census tool can be extended); record tree manifests alongside the priv trees — otherwise every future audit re-derives this by hand |

Non-gaps: V3 sandbox consistency needs no action; the 1.00-era ROM and
`syn_v1.mpq` are reference artifacts, not boot data.

## 6. Verification (all re-runnable, read-only)

```sh
python3 tools/fleet/provenance_114d.py            # census + summary
git diff --check && python3 tools/repo_guard.py tree
sha256sum priv/game/1.14d/patch_d2.mpq            # 918ab736…24.695.068 B
python3 tools/mpq.py list priv/game/1.14d/patch_d2.mpq
```

Cross-checks cited from prior lanes and re-confirmed here where the bytes
survive: wave-21 member hashes/offsets (exact), `MANIFEST.txt` rows
(match), `D2S_114B_TABLE_MANIFEST.md` tome/patch pins (`8f8613c4…`,
`81470b76…` — match), `run_boot.py PATCH_D2_114B` pin (match).
