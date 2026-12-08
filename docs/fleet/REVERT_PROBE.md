# revert.lst probe — naming the 1.14b patch_d2.mpq unknowns (glm2-revert-lst)

Lane goal: NAME the 123 `nofmt` blocks the full asset sweep found in the
1.14b tome's `Common\patch_d2.mpq` (209 unnamed blocks, no listfile).
Driver: `tools/revert_probe.py` (stdlib only; reads the sweep lane's
state — 0 new extracted bytes). Outputs (names/counts/hashes only) under
gitignored `build/glm2-revert-probe/`; tests in `tests/glm_wave2/`.

## HEADLINE (run-002, 2026-10-08)

**named 123/123 nofmt blocks (all NAMED-NONASSET, all HIGH confidence);
asset-format conflicts 0; unresolved 0; probe validation 42 agree /
1 renamed / 0 disagree.** Every nofmt block is named by Blizzard's own
`lod_patch.lst` via the archive's hash table. The 123 are the patch's
game-data payload, not assets: 62 excel `.txt` + 42 compiled `.bin`
tables (armor.bin 85,652 B largest), 9 `patchstring.tbl` (9 languages),
4 `.wav` sfx, 4 Mac `D2Resources.rsrc`, 1 `.COF`, 1 extensionless
`data\IAmExpansion` (32 B LoD marker). 4,745,506 B total.

## Identity evidence (what Blizzard actually ships here)

- **revert.lst EXISTS — embedded in the 1.14d patcher EXEs**, not on
  disk: both patchers carry MPQ members `revert.lst` (974,820 / 813,178
  B), `patch.lst`, `delete.lst`, `hdfiles.lst`, `prepatch.lst`, stored
  ENCRYPTED|COMPRESS — invisible to ASCII grep (a grep-only "absent"
  conclusion is wrong). The tool auto-extracts revert.lst + patch.lst
  once into `<out-dir>/lst/` (idempotent, read-only sources).
- **Format (from the extracted bytes):** CRLF, semicolon-separated.
  revert.lst = `path;path` (field 2 == field 1); patch.lst =
  `path;basename;0x0` (field 3 is `0x0` on all 217 lod_patch.lst lines).
  **Names only — no sizes, no CRC32s, no MD5s** — so checksum joins are
  impossible with these files; identity is the hash-table probe fed by
  Blizzard's own names.
- **The hash probe is decisive:** a name is accepted only if its slot
  (HashString(name,0)) AND both 32-bit name hashes (types 1+2) match a
  hash-table entry — ~2^-64 false-positive odds; exactly how StormLib
  resolves names, listfile or not. `lod_patch.lst` alone (217 names)
  probes **209/209 blocks incl. 123/123 nofmt**
  (run-002/lst_only_coverage.txt). run-002 corpus: 32,003 names (4
  embedded lists; 1.14d patch listfile; d2data/d2char/d2exp; census
  tree); 0 blocks with multiple distinct names.
- **sha256 corroboration/validation:** 42 blocks sha256-identical to
  named 1.14d/base-archive files probe to exactly those names; block
  147 probes as `...\cinematicselectexp.dc6` while its bytes equal 1.14d
  `CinematicsSelectionEXP.dc6` — a verified cross-generation RENAME.
  Primary-name order: hash-probe (authoritative for THIS archive) >
  sha256 name > manifest.
- **Checksum manifests:** `--manifest PATH` accepts revert.lst-style
  `name [size [crc32]]` files (size first, then CRC32; size-only joins
  labelled LOW). Unused here; per-block CRC32s are reported, so a
  checksum-bearing manifest joins offline.

## Results (123/123 named; census proposals: none)

| class | count | note |
|---|---|---|
| NAMED-NONASSET | 123 | every extension is a non-asset format; agrees with the sweep's 100% decoder-rejection sniff |
| NAMED-ASSET-CONFLICT | 0 | no block gained an asset-format name the sniffer rejected — nothing for the census |
| UNRESOLVED | 0 | every block hit a corpus name |

Confidence: 123 HIGH (hash-probe on Blizzard's own names).

## Honesty notes

- The probe proves the NAME is a real entry of this archive; it does not
  byte-verify each block parses as its extension implies (the structural
  sniffers already rejected all six asset formats; txt/bin/tbl/wav/rsrc/
  cof were not parsed here). "Non-asset" is name-corroborated.- No checksum manifest was available, so manifest joins ran empty; the
  reported crc32/size columns keep that a one-command join later.
- Yield depends on the corpora; names outside them would stay UNRESOLVED.
- run-001 (without the embedded lists) named 209/209 identically; run-002
  adds Blizzard-list provenance per block.

## Reproduce

    python3 tools/revert_probe.py --out-dir build/glm2-revert-probe/run-<uniq>
    python3 -m unittest tests.glm_wave2.revert_probe_test -v   # 19 tests
    # optional: --manifest PATH (lines: name [size [crc32]])

run-002: 209/209 probed; validation 42/1/0; 123 x NAMED-NONASSET; ~5 s.
