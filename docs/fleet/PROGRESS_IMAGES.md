# Progress images (w43-gallery-xp66)

Bounded, read-only progress image index/gallery built from **real,
captured** frozen-run screenshots and their provenance records.
Originally built by `w20-progress-images` from the w17-world captures;
wave 25 added the first world capture (`build/w22-world-unit/gfx/
run-8y84fweh/final-frame.png`) as a labelled stage; wave 28 added the
sealed `w24-world-play/run-3fneosm3` evidence — actual in-world
movement, Warriv dialogue, and files-only save/exit/reload; wave 32
added the immutable `w26-registry-reload` full-state cycles
(`run-kwkc5589/fullstate1`, `final-1zx9tpki/fullstate2`) and the
`w29-world-gameplay/run-myj1gums` inventory/character panels; wave 34
added the immutable `w32-bridge-exit` **successful** run
(`exit-route-f1rfnj5v`) as a separate Blood Moor stage — the exact
observed level1 -> level2 transition; wave 37 added the sealed
`w33-combat-observation` run `observe-0xvelqfy` as a distinct Blood
Moor **combat** stage — one validated deliberate attack/damage/kill
with exact normalized client health 100% -> 100% -> 35.9375% -> 0% and
persisted experience 0 -> 33, restated only from the run's own
validated owner records; wave 40 adds two sealed **reload** stages —
the `w36-combat-reload` run `reload-sh4st9x9` (the w33 combat save
reloaded and re-saved, live XP33 restated at loaded-world/
reload-stable/pause by the run's own read-only telemetry, "scoped
reload/resave XP33 established; no further combat or general
persistence claim") and the `w38-gameplay-loop` damaged-state reload
run `run-3-jogq0ejb` (reloads run-2-s2koarx1's damaged saved state;
live client-observed HP 12800/14080 distinguished from the saved
bitstream HP 12921/14080; "intended outgoing combat remains unproved")
— through the existing run-log/parent-log adapters with no new schema,
while every older stage, the original Blood Moor stage with its own
"No deliberate attack/kill or validated health-memory claim." guard,
failed attempts and LIMIT lines included, stays visible as historical
context; wave 43 adds the sealed `w41-targeted-gameplay` run
`run-3-h8x8pmez` as a distinct **combat** stage — the ordinary attack
on an actively selected same-unit Zombie target (id21, type1,
health 32768 -> 0, mode12) with live/saved XP 33 -> 66 and HP 14080
unchanged, restated only from the run's own sealed records and the
parent task's verification-log lines naming that run exactly — with
no fresh-session XP66 reload claimed (that is the separate boot
owner's pending task). Owned by `w43-gallery-xp66` (successor to
terminal `w40-gallery-reload`, itself successor to terminal
`w37-combat-gallery`). Wave 44 (`glm2-gallery-expansion`, 2026-10-08)
re-checked the gallery **unchanged**: it examined the five wave-44
evidence lanes named in `docs/fleet/outbox/glm2-*.md` and added **no
stage** — none of them publishes gallery-compatible evidence (no
captured PNGs, no screenshots manifests, no run records), and this
gallery does not stage worker reports or invent evidence; the check
and the restated lane facts are recorded under "Wave 44 check (no
stage added)" below. The stage table, totals and every claim below
are w43's, byte-for-byte.

## Evidence used (all read-only, hash-verified before display)

| stage | evidence | sha256 | result |
|---|---|---|---|
| historical | `build/w17-world/evidence.json` | `e97a11ca…d81f8ab5` | 2/2 match; no world frame (final framebuffer 0 bytes, `cpu-trap pc=00464d65`) |
| first world capture | `build/w22-world-unit/gfx/run-8y84fweh/screenshots.json` | `841c016d…e0d3d5f` | 3/3 match; world frame observed; `kind=timeout seconds=65`; `unresolved 0` |
| w24 run record (no images) | `build/w24-world-play/run-3fneosm3/evidence.json` | `386af16a…ec001a` | 5 attempt records restated verbatim; LIMIT lines verbatim |
| w24 attempt2 | `…/attempt2-png/manifest.json` | `b415e4a9…378aab` | 11/11 match; movement + Warriv greeting |
| w24 attempt3 | `…/attempt3-png/manifest.json` | `2e58db72…f4b465` | 14/14 match; failed save attempt retained |
| w24 attempt4 | `…/attempt4-png/manifest.json` | `e9779dc6…6ce715` | 9/9 match; successful Save and Exit |
| w24 attempt6 | `…/attempt6-png/manifest.json` | `8998c6c3…b31593` | 7/7 match; files-only reload, second save, observed exit |
| w26 fullstate1 | `build/w26-registry-reload/run-kwkc5589/fullstate1-png/manifest.json` | `a46132c6…e2b95cbb` | 7/7 match; registry-exact full-state reload cycle; run-log facts verbatim |
| w26 fullstate2 | `build/w26-registry-reload/final-1zx9tpki/fullstate2-png/manifest.json` | `47fd0a62…2f8bd4a4` | 7/7 match; second fresh full-state cycle; run-log facts verbatim |
| w29 panels | `build/w29-world-gameplay/run-myj1gums/panels-png/manifest.json` | `7fcdd73c…22870a6e` | 11/11 match; inventory/character panels; run-log facts verbatim |
| Blood Moor (wave 34) | `build/w32-bridge-exit/exit-route-f1rfnj5v/exit-png/manifest.json` | `1d5ced66…d651a` | 21/21 match; pixel-exact conversions of the captured PPMs; 22 owner-verify-log lines naming this run restated verbatim (17 STATE rows); run's own 389-entry sealed artifact manifest; shared parent visual-review restated at stage level |
| Blood Moor combat (wave 37) | `build/w33-combat-observation/observe-0xvelqfy/observe-png/manifest.json` | `14b6dd79…11f6fd` | 26/26 match; pixel-exact conversions of the captured PPMs; run's own validated combat record restated verbatim (classification, one target identity, raw client health 32768 -> 11776 -> 0 over max 32768, normalized 100 -> 100 -> 35.9375 -> 0, experience 0 -> 33, save 980 -> 985 bytes, limitations) and seal-covered by the run's own 663-entry artifact seal; 5 combat observations bound to their captures; run's own plain-text visual review at stage level |
| XP33 combat-save reload (new, wave 40) | `build/w36-combat-reload/reload-sh4st9x9/observe-png/manifest.json` | `cb3c916c…f6c33a2` | 7/7 match; pixel-exact conversions of the captured PPMs; the run's own sealed artifact manifest (389 entries incl. canonical library) and its own plain-text visual review restated verbatim ("XP is established by read-only telemetry, not inferred from UI"); no parent-log line names this run, so none is attached |
| Damaged-state reload (new, wave 40) | `build/w38-gameplay-loop/run-3-jogq0ejb/observe-png/manifest.json` | `2a249846…2ae817b` | 7/7 match; pixel-exact conversions of the captured PPMs; the run's own sealed artifact manifest (389 entries incl. canonical library) plus exactly the 3 parent-log lines naming this run restated verbatim (seal 618 artifacts; frozen closure/180s bound/ExitProcess0; independent save XP 33 -> 33); the owner's `run3 …` lines name no run and stay excluded |
| Second Zombie kill, saved XP 33 -> 66 (new, wave 43) | `build/w41-targeted-gameplay/run-3-h8x8pmez/observe-png/manifest.json` | `fbb72eb5…407da9` | 27/27 match; pixel-exact conversions of the captured PPMs; the run's own sealed artifact manifest (389 entries incl. canonical library `7fcfcedf…`) and exactly the 5 parent verification-log lines naming this run restated verbatim (seal 662 artifacts; frozen closure/180s bound/ExitProcess0; independent save XP 33 -> 66 with 244 valid health observations; the attack PASS line and the saved `HP 14080 -> 14080 XP 33 -> 66` RESULT line); no STATE rows of the exact recorded shape exist, so nothing binds per-image; sibling run-1/run-2 lines and the unnamed `PASS bounded run count 3 …` summary stay excluded |

Total: 159 embedded captures (2 historical + 3 first-world + 41 w24 +
14 w26 + 11 w29 + 21 Blood Moor + 26 Blood Moor combat + 7 w36 reload
+ 7 w38 damaged reload + 27 w41 targeted-combat) across 15 labelled
stages. (Wave 44 added no stage — see the next section.)

## Wave 44 check (2026-10-08): no stage added

The wave-44 roster proposed five candidate "stages", all from
`docs/fleet/outbox/glm2-*.md`: the apple shell 20-case suite
(`glm2-apple-shell`), the difftest 58/60 verified-identical corpus
(`glm2-difftest-scale`), the audio production 124-check path
(`glm2-audio-evidence`), the import census 263/371 bound
(`glm2-import-census`) and the asset census 951/971 real files decoded
(`glm2-asset-census`). **None is stageable, and none was staged.**
These are unit-test suites and static censuses: they publish no
captured PNGs, no frozen source captures, no screenshots manifests and
no w24-style run records. The gallery's three evidence kinds (artifacts
PNG map, screenshots manifest, run record) and its core guarantee —
real captured frames only, owner-published files restated verbatim,
"nothing is invented for a file that does not exist" — leave no honest
way to stage a worker report: authoring an "evidence" file for the tool
to restate would make this gallery present its own words as
owner-published, hash-verified records, and a text-evidence stage kind
does not exist in the unchanged tool (a change only the gallery owner
can make; proposed in `docs/fleet/outbox/glm2-gallery-expansion.md`).

Evidence that the gate really closes (all run 2026-10-08, worktree
root; the tool is byte-identical — `python3
tests/test_fleet_progress_gallery.py` -> `Ran 54 tests` / `OK`):

```sh
# no gallery-compatible evidence exists in any wave-44 run tree:
find build/glm2-apple-shell build/glm2-asset-census \
     build/glm2-audio-evidence build/glm2-boot-mining \
     build/glm2-difftest-scale build/glm2-import-census \
  \( -name '*.png' -o -name 'manifest.json' -o -name 'evidence.json' \
     -o -name '*.ppm' -o -name 'screenshots.json' \)
# (no output — zero matches)

# the unchanged tool refuses every published wave-44 JSON, writing
# nothing (exit 2):
python3 tools/fleet_progress_gallery.py \
  --stage "w44 probe: import-census=build/glm2-import-census/run-20261008-wave44/census.json" \
  --out build/glm2-gallery-expansion/probe-out/import-census
# fleet_progress_gallery: evidence is neither an artifacts object nor a
# screenshots manifest; nothing written (no image is ever synthesized)
#   same refusal (rc=2) for build/glm2-asset-census/run-001/census.json,
#   build/glm2-difftest-scale/dsetup-run2/report.json,
#   build/glm2-difftest-scale/storm-run1/report.json,
#   build/glm2-boot-mining/boot_mining.json;
#   build/glm2-gallery-expansion/probe-out/ stayed empty
```

The five lane facts themselves are real and were re-verified read-only
(the owner reports remain the records; commands per the owners' docs):

- audio production: re-ran the owner's published gcc fixture binary
  `build/glm2-audio-evidence/run-LAOFkQwM/gcc` -> `audio production:
  PASS stub dispatch lane, authored WAV -> mixer render with exact
  FNV-1a oracles, corrupt-wav rejection, stop/start/stop idempotence
  (124 checks)`, rc=0.
- import census: `python3 tools/import_census.py` ->
  `263/371 imports bound (70.9%) | stub-known 46 | missing 62`, rc=0
  (371 imports / 19 DLLs; WS2_32/DSOUND/ijl11 entirely by ordinal).
- asset census: `nice -n 10 python3 tools/asset_census.py --root
  build/glm2-asset-census/extract-001 --out-dir
  build/glm2-gallery-expansion/asset-census-recheck` -> `done: 951/971
  OK in 2.3s (not run: 0)`, rc=0 (dc6 151/171, dcc 679/679, dt1 5/5,
  ds1 99/99, dat 17/17; failures are damaged source bytes).
- apple shell: `python3 tests/glm_wave2/apple_shell_test.py` ->
  `apple_shell_test: run=20 failures=0 skipped=0`.
- difftest corpus: `python3 tests/glm_wave2/difftest_scale_test.py` ->
  `Ran 6 tests` / `OK`; `python3 tools/recomp/difftest/test_difftest.py`
  -> `Ran 23 tests in 1.648s` / `OK`; corpus totals restated from the
  owners' published `build/glm2-difftest-scale/corpus_tables.md`:
  dsetup 38 VI / 1 DIVERGED (`__chkstk 0x00407e50`, reference policy)
  / 1 UNSUPPORTED-OPS (`FUN_0040abd0`, BRANCHIND without table) of 40,
  storm 20/0/0 of 20 — 58/60 verified-identical.

The gallery therefore still says exactly what it said at wave 43:
15 stages, 159 captures, "reload pending", nothing about wave 44.
`python3 build/w43-gallery-xp66/check_historical.py` ->
`historical stages compared: 14 | differences: NONE — all 14 preserved
identically`.

## Sealed formats the tool now reads (three evidence kinds)

1. **artifacts evidence** (w17 style): JSON object with an `artifacts`
   map of PNG path → sha256.
2. **screenshots manifest** (w22 style): JSON array of `{source,
   source_sha256, png, png_sha256, pixel_exact}`; PNGs are shown only
   when BOTH the PNG hash and the frozen source PPM hash match the live
   tree, and a sibling `evidence.json` (w22) restates run facts.
3. **run record** (w24 style): JSON array of per-attempt records
   (`run`, `rc`, `blocker`, `stats`, `input`, `world` state rows,
   `saves`). This stage embeds **no images**; it restates every attempt
   verbatim — `attempt5 rc=2 "no guest input executed"` (the failed
   full registry-state replay) stays visible — plus, hash-verified,
   each attempt's sealed runner report
   (`frozen/build/<attempt>/report.json`: status/scope, e.g.
   `guest-exit`, `native startup probe; not gameplay, not a menu
   claim`) and the run's own `LIMIT` lines from `verify-final.log`
   verbatim.

Five read-only format adapters bind stage-specific facts to images:

- **attempt-facts adapter**: a manifest in `<attempt>-png/` with no
  sibling `evidence.json` takes its facts from the parent run record
  (the record whose `run` key equals the directory name minus the
  trailing `-png`).
- **run-log facts adapter** (w26/w29 layout): a manifest whose run
  directory publishes **no evidence.json at all** takes its facts from
  the owning run's own published files, restated verbatim and
  hash-verified — the run's `verify-final.log` (PASS and LIMIT lines),
  its own string-observation `visual-review.json` (`reviewed` file
  names, `observations` strings, `observed`, `acceptance`,
  `not_claimed`) and its own sealed artifact `manifest.json` (path→
  sha256 entries, including the canonical library). Nothing is invented
  for a file that does not exist; seal entries are labelled "run's own
  seal" (recorded, not live-reverified). Per-image, only exact file
  names from the run's own `reviewed` list attach, and only to
  hash-verified captures; the observation strings stay at stage level
  (their format pairs no per-image hashes, so no per-image pairing is
  inferred).
- **parent-log supplement** (new in wave 34, for the
  w32-bridge-exit layout): a run directory that publishes **only its
  own sealed artifact manifest** — no `verify-final.log` or
  `visual-review.json` of its own — gains the lines of the parent
  task's shared verification log **that name this run exactly** (known
  marker `PASS|LIMIT|STATE|RESULT` + the run directory name as second
  token), restated verbatim with the log hash-verified. Sibling-route
  lines and lines naming no run (the owner's final `RESULT …` and
  `PASS EXACT TRANSITION …` summary lines) are **excluded**, so a
  shared log never bleeds another route's facts into this stage.
  STATE lines of the exact recorded shape
  (`STATE <run> <label> tile <x> <y> level <id>`) additionally bind
  their level/tile fact to the capture whose file stem ends with the
  label — verified matches only. A malformed line is restated as a
  line but never bound to an image. A shared plain-text parent
  `visual-review.txt` is restated verbatim **at stage level only** (it
  pairs no per-image hashes, so nothing in it attaches to individual
  images).
- **combat-record adapter** (new in wave 37, for the
  w33-combat-observation layout): a run directory that publishes its
  own validated combat record `combat-result.json` gains that record
  restated verbatim and hash-verified — `classification`, target
  identity (unit/type/id/class/visible_name/path/statlist), per-label
  target observations (raw client `hp_raw`/`maxhp_raw`/`mode`/
  `presents`), the record's own `normalized_health_percent` list,
  `experience_before`/`experience_after`, save sizes and its own
  limitation strings. When the run also publishes its own immutable
  artifact seal (`artifact-seal.json`) that covers the record's exact
  path and sha256, the coverage is stated ("covered", seal entry
  restated, not live-reverified beyond this hash equality). A
  per-label observation binds to the capture whose file stem ends with
  the label — verified matches only; every other capture carries no
  combat row. When the run publishes no verification log of its own,
  the parent task's shared verification log still contributes only
  lines naming the run exactly (the exact-name gate unchanged; the w33
  owner log names no run in second-token position, so nothing from it
  is attached). The run's own plain-text `visual-review.txt` (it pairs
  no per-image hashes) is restated verbatim at stage level only. A
  record that does not parse as the recorded shape contributes no
  combat facts and binds nothing.
- **visual-review adapter**: `visual-review.json` next to the manifest
  (or one level up) contributes per-image observations, attached only
  when the observation's recorded sha256 equals the entry's verified
  current hash and it names that exact PNG. Matching world-record state
  rows attach by exact file-stem/label equality. Observations are
  restated verbatim (e.g. "Actual Warriv greeting dialogue visible
  above player/NPC."), never inferred — and never cross-attached
  between attempts that share a file name but not bytes.

Wave 40 adds **no new format or adapter**: both reload stages are
served by the existing run-log facts adapter (each run's own sealed
artifact `manifest.json`, and for w36 also its own plain-text
`visual-review.txt`, restated verbatim) plus the parent-log
supplement's unchanged exact-name gate (`PASS|LIMIT|STATE|RESULT` +
the run directory name as second token — which attaches the three
`run-3-jogq0ejb` lines for w38 and nothing for w36, whose parent log
names no run). Wave 43 adds **no new format or adapter either**: the
w41 targeted-combat stage is served by the same unchanged run-log
facts adapter (the run's own 389-entry sealed artifact `manifest.json`)
plus the same unchanged parent-log supplement (five
`run-3-h8x8pmez` lines of the w41 parent `verify-final.log`; the log
contains no `STATE` line of the exact recorded shape, so nothing
binds per-image, and no run publishes a review file in this layout).

## What the gallery claims — and never claims

- Every embedded image is a real captured frame, hash-checked against
  the manifest/evidence AND (for manifest stages) its frozen source
  capture, plus a PNG signature/IHDR check. Byte-for-byte embedding; no
  mockups, no re-rendering. A missing, drifted, not-png, too-large,
  missing-source or stale-source entry is **labelled**, never replaced.
- Movement/dialogue wording appears only where the run's own state rows
  and its own hash-matched visual-review observations cover the exact
  image; state rows are labelled "observer read, not pixel inference".
  Rain and other visual differences are explicitly weather, not
  movement proof.
- Limitations stay visible next to the pictures, word-for-word from the
  owning run: `LIMIT full registry replay failed before guest
  execution; reload uses saved files with fresh registry` and
  `LIMIT runner strict remains false: status guest-exit (not a returned
  entry); no aggregate/general-gameplay claim`. A guest-exit report
  status is restated as an observed exit, not a strict pass.
- **Failed history is preserved and annotated, never erased:** the w24
  stage keeps its own recorded failed full-state replay (`attempt5
  rc=2`, "no guest input executed") and its LIMIT lines verbatim. The
  w26 full-state cycles are **distinct evidence from a different run**:
  their own PASS lines (`all9 registry values exact type/bytes
  before/after`, `SaveHero980 checksum6723dfa5 -> full-state reload ->
  movement(4873,4228) to(4880,4228) -> save980 checksum62df9de4`,
  `second fresh full-state cycle from first replay output; all9
  registry records byte-identical`) annotate — not upgrade or merge —
  that older failure. The w26 LIMIT (`legacy type7 restoration is
  explicit/evidence-backed; not automatic recovery of ambiguous
  exports`) is restated too. No stage's status is reworded by a newer
  run.
- **Blood Moor stage (wave 34) facts come only from owner evidence.**
  The stage label quotes the owner's `build/w32-bridge-exit/verify.py`
  final line verbatim: `PASS EXACT TRANSITION level1 (4999,4244) ->
  level2 (5019,4245); final (5038,4246) level2; same player/path/owner`.
  The per-capture STATE rows restated from the owner's verification log
  carry the same facts: `cross-2 tile 4999 4244 level 1` and
  `cross-3 tile 5019 4245 level 2` (observer reads, not pixel
  inference). The shared parent visual review is restated verbatim and
  keeps its own guard sentence: "No deliberate attack/kill or validated
  health-memory claim." Enemies are visible in the final scene per that
  review; **no combat claim of any kind is made by this gallery**.
  "Blood Moor" naming comes from the owner's own words (status
  "transition from Rogue Encampment (level1) to Blood Moor (level2)";
  review "Frame16-route-map: visible Blood Moor label").
- **Blood Moor combat stage (wave 37) facts come only from validated
  owner records.** The stage label quotes the owner's
  `build/w33-combat-observation/verify.py` PASS line verbatim:
  `PASS Blood Moor target type1/id14/class5 same unit/path/stat owner:
  health32768 ->11776 ->0, mode12 corpse; player attack mode7;
  persisted experience0 ->33`. The run's own validated combat record
  (`combat-result.json`, hash-verified and covered by the run's own
  663-entry artifact seal) is restated verbatim: classification
  "validated client-observed attack/damage/kill with persisted
  experience corroboration"; one target identity (type1/id14/class5,
  "Zombie", unit 7d8a4b00) with all five recorded observations
  resolving to it; raw client health 32768/32768 -> 11776/32768
  (35.9375%) -> 0 with the record's own normalized sequence
  `[100, 100, 35.9375, 0, 0]`; persisted experience 0 -> 33 with save
  bytes 980 -> 985 (checksum-validated by the owner); and the record's
  own limitations, word-for-word. The five combat captures
  (18-target-before, 19-attack-start, 20-attack-mid, 21-attack-end,
  22-attack-released) each carry their observation as a hash-gated
  owner-record read labelled "not pixel inference"; the gallery
  derives nothing from pixels. **One validated deliberate kill — not
  general combat:** the record's own limitations are restated
  verbatim, including "No second session reload of combat save or
  broader combat-system acceptance." and "No cross-run monster
  identity equivalence". **That stage itself still claims no
  combat-save reload:** its recorded limitation stays word-for-word
  and unchanged; where this gallery now also stages a later boot
  owner's distinct verified reload run (below), that stage's own
  recorded scope applies and this record's limitations are not
  re-worded or upgraded by it.
- **The wave-40 reload stages claim scoped reloads only — never a
  second kill, never HP from pixels.** The `w36-combat-reload` stage
  label quotes the owner's verify.py PASS lines verbatim: live XP33 at
  loaded-world/reload-stable/pause (present762/822/843, unit7e1c2500
  class4/id1 level1 tile4873,4228), the independent bitstream save
  `XP33 ->33` (input/output 985 bytes, checksum-valid), and the
  owner's own scope `scoped reload/resave XP33 established; no
  further combat or general persistence claim`; the run's own review
  sentence "XP is established by read-only telemetry, not inferred
  from UI." is restated at stage level. The `w38-gameplay-loop`
  run-3-jogq0ejb stage label likewise quotes the owner's run3 PASS
  lines verbatim, and the two HP values stay **distinct
  owner-recorded values from different sources**: the saved bitstream
  HP 12921/14080 (the owner's independent save parse) versus the live
  client-observed HP 12800/14080 (read-only telemetry) — the gallery
  never merges them and never infers any HP from pixels. Neither
  reload stage claims a second kill: the w36 owner records "no further
  combat or general persistence claim", the w38 owner records
  "intended outgoing combat remains unproved" and "no
  outgoing-hit/kill claim" for run2, and XP stays 33 across both.
  These are distinct labelled runs annotating — not upgrading or
  re-wording — the wave-37 combat stage's own no-reload limitation.
- **The wave-43 combat stage claims one recorded bounded attack —
  never general combat, and never a fresh-session XP66 reload.** The
  `w41-targeted-gameplay` run-3-h8x8pmez stage label quotes the
  owner's verify.py PASS/RESULT lines verbatim: the ordinary attack
  was admitted only after an active same-unit target confirmed at
  presents2341/2344 (`id21 Zombie health32768 ->0 mode12;
  live/saved XP33 ->66; HP14080 unchanged`; `RESULT … saved HP 14080
  -> 14080 XP 33 -> 66`). Facts come only from the run's own 389-entry
  sealed artifact manifest and the five parent verification-log lines
  naming the run exactly; the owner's independent save parse
  (checksum/bitstream, GCC/Clang 12/12 full parses/roundtrips) is the
  XP 33 -> 66 source — the gallery reads no HP or XP from pixels, and
  with no STATE rows of the exact recorded shape no fact is bound to
  any individual capture. This is a **different run and target record**
  from the wave-37 combat stage (id14 there, id21 here): no cross-run
  monster identity equivalence is claimed, and the wave-37 record's
  own limitations stay word-for-word unchanged. The w41 owner's
  honest failures stay preserved in its own records (run1 stalled
  level1 and run2 had no class5 candidate, both explicit attacks
  suppressed, saved HP14080/XP33 unchanged): those runs are **not**
  staged here and are not re-worded by this stage. **No fresh-session
  XP66 reload is claimed anywhere in this gallery**: per the wave-43
  roster the XP66 reload is the separate boot owner's pending task
  (`w43-xp66-reload`), and until that owner's final verified record
  this gallery says "reload pending", nothing more.
- **The original Blood Moor stage keeps its no-combat claim,
  historical:** the wave-34 `exit-route-f1rfnj5v` stage is unchanged —
  its shared review's guard sentence "No deliberate attack/kill or
  validated health-memory claim." is still restated verbatim at that
  stage, and this gallery still makes no combat claim there. The two
  stages are separate labelled evidence: the level transition (wave
  34) and the one deliberate kill (wave 37) are distinct runs, and
  neither re-words nor upgrades the other.
- The two earlier bounded routes (`exit-route-_qhiwy9n`,
  `exit-route-ztxvqqqn`) both ended at level 1 and are preserved by
  their owner as unsuccessful attempts; only the successful route is
  staged here (this task's mission), and the stage banner states that
  it is the successful run — the earlier routes stay historical in the
  owner's published records (`build/w32-bridge-exit/route-rationale.txt`,
  `verify-final.log`), not erased and not re-worded.
- Each stage's status/blocker is restated verbatim; no newer boot
  status is claimed anywhere, and no boot/canonical ownership is
  asserted (per the current roster `w36-combat-reload` is the sole
  authorized boot successor and root has accepted its verify, as well
  as the `w38-gameplay-loop` verify; those run trees are published
  immutable output and are only ever read; `w33-combat-observation`
  is DONE with no production source change and this task duplicates
  no one's work).
  The w29 panels stage
  restates its own acceptance ("Inventory and character panel
  open-close visually verified; player coordinates independently
  unchanged."), its panel observations (displayed values only, "no
  direct health-memory validation"; "panel-induced screen shifts do
  not imply player movement") and its own `not_claimed` list verbatim.

## Usage

```sh
# the wave-43 deliverable (fifteen labelled stages) — exact command kept in:
sh build/w43-gallery-xp66/command.sh
# … i.e. the fourteen wave-40 stages (labels unchanged) plus:
#   --stage "Second Zombie kill, saved XP 33 -> 66: w41-targeted-gameplay run run-3-h8x8pmez (owner verify.py: PASS run-3-h8x8pmez ordinary attack admitted after active same-unit target at2341/2344; id21 Zombie health32768 ->0 mode12; live/saved XP33 ->66; HP14080 unchanged; RESULT run-3-h8x8pmez saved HP 14080 -> 14080 XP 33 -> 66; PASS bounded run count 3 ; actual captures and independent saves verified; no general gameplay acceptance; …; no fresh-session XP66 reload is claimed by this gallery — that is a separate boot owner's pending task)"=build/w41-targeted-gameplay/run-3-h8x8pmez/observe-png/manifest.json \
#   --out build/w43-gallery-xp66

# the wave-40 deliverable (fourteen labelled stages) — unchanged command:
sh build/w40-gallery-reload/command.sh
# … i.e. the twelve wave-37 stages (labels unchanged) plus:
#   --stage "XP33 combat-save reload: w36-combat-reload run reload-sh4st9x9 (owner verify.py: PASS live loaded-world present762 XP33 unit7e1c2500 class4/id1 level1 tile4873,4228; …; PASS scoped reload/resave XP33 established; no further combat or general persistence claim; run's own review: XP is established by read-only telemetry, not inferred from UI; one scoped reload/resave, not general persistence acceptance, no second kill)"=build/w36-combat-reload/reload-sh4st9x9/observe-png/manifest.json \
#   --stage "Damaged-state reload: w38-gameplay-loop run run-3-jogq0ejb (owner verify.py: PASS run3 loaded-world present762 live HP12800/14080 XP33; …; PASS run3 independent resave HP 12921 -> 12921 XP 33 -> 33; PASS exactly three bounded runs; no further boot; intended outgoing combat remains unproved; owner records distinguish saved bitstream HP 12921/14080 (independent save parse) from live client-observed HP 12800/14080 (read-only telemetry), never inferred from pixels; reloads run-2-s2koarx1's damaged saved state; no second kill, no outgoing-hit claim, XP stays 33)"=build/w38-gameplay-loop/run-3-jogq0ejb/observe-png/manifest.json \
#   --out build/w40-gallery-reload

# the wave-37 deliverable (twelve labelled stages) — unchanged command:
sh build/w37-combat-gallery-command.sh
# … i.e. the eleven wave-34 stages plus:
#   --stage "Blood Moor combat: w33-combat-observation run observe-0xvelqfy (owner verify.py: PASS Blood Moor target type1/id14/class5 same unit/path/stat owner: health32768 ->11776 ->0, mode12 corpse; player attack mode7; persisted experience0 ->33; one validated deliberate kill, not general combat, no combat-save reload claim)"=build/w33-combat-observation/observe-0xvelqfy/observe-png/manifest.json \
#   --out build/w37-combat-gallery

# wave-34 output (unchanged command, still reproducible):
#   same command minus the combat stage, --out build/w34-gallery-bloodmoor

# single-evidence mode (w20 behaviour, unchanged default):
python3 tools/fleet_progress_gallery.py            # w17 evidence -> build/w20-progress-images
```

`--stage LABEL=PATH` is repeatable; PATH may be any of the three
evidence kinds (labels may contain `=`; splitting is on the last `=`).
Bounds: `--max-images 32` per stage, `--max-embed-mib 8` per image.
Outputs are `index.html` (self-contained: inline CSS, byte-for-byte
data URIs, no external/remote references) and `index.json` (same facts,
no image bytes). Re-running rewrites only these two files. Predecessor
outputs (`build/w20-progress-images`, `build/w28-gallery-reload`,
`build/w32-gallery-current`, `build/w34-gallery-bloodmoor`,
`build/w37-combat-gallery`, `build/w40-gallery-reload`) are never
written.

Exit codes: `0` gallery written, all entries match; `1` gallery written
but ≥1 entry is drifted/missing/not-png/too-large/missing-source/
stale-source, or a whole stage is missing (labelled, not synthesized);
`2` every stage's evidence is missing/unreadable/has no PNG artifacts
(a run-record stage with no readable attempt records also counts as
unusable), a `--stage` argument is malformed, or the output path was
refused — nothing is written. The tool refuses any `--out` inside an
evidence tree.

## Verification (run 2026-10-07, all outputs real)

```sh
python3 tests/test_fleet_progress_gallery.py
# Ran 54 tests in 3.884s — OK
#   (53 inherited tests + 1 new: the real sealed w41-targeted-gameplay
#    run-3-h8x8pmez combat stage (27/27 match; the run's own 389-entry
#    sealed artifact manifest + exactly the 5 parent-log lines naming
#    the run restated, sibling run-1/run-2 lines and the unnamed
#    summary excluded by the unchanged exact-name gate; no STATE rows,
#    so nothing binds per-image), strictly read-only with before/after
#    input hashes)

sh build/w43-gallery-xp66/command.sh
# rc=0; 15 stages; 159 embedded captures (159/159 match); wrote
# index.{html,json}; w41 stage 27/27 with the 5 named parent-log
# lines restated (4 PASS + 1 RESULT, 0 STATE rows)

python3 build/w43-gallery-xp66/check_historical.py
# historical stages compared: 14 | differences: NONE — all 14 preserved
# identically (labels, evidence hashes, per-entry states and current
# hashes vs build/w40-gallery-reload/index.json)

sha256sum -c build/w43-gallery-xp66/inputs-before.txt
# 373/373 input files: OK (unchanged) — the 314 wave-40 inputs (kept
# for lineage) + 59 new w41 files (PNG manifest, 27 PNGs, 26 frozen
# source PPMs + entry.frame.ppm, sealed manifest.json (389 entries),
# artifact-seal.json (662 entries), parent verify-final.log +
# verify.py); re-checked after generation and after the verify re-runs

nice -n 10 python3 build/w41-targeted-gameplay/verify.py   # read-only re-run
# rc=0; final lines:
# PASS run-3-h8x8pmez ordinary attack admitted after active same-unit target at2341/2344; id21 Zombie health32768 ->0 mode12; live/saved XP33 ->66; HP14080 unchanged
# RESULT run-3-h8x8pmez saved HP 14080 -> 14080 XP 33 -> 66
# PASS bounded run count 3 ; actual captures and independent saves verified; no general gameplay acceptance

python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Wave-44 re-check (2026-10-08, `glm2-gallery-expansion` — no stage
added): `python3 tests/test_fleet_progress_gallery.py` -> `Ran 54
tests in 3.821s` / `OK` (tool byte-identical; no new test needed —
nothing was added to stage); `python3
build/w43-gallery-xp66/check_historical.py` -> `historical stages
compared: 14 | differences: NONE — all 14 preserved identically`;
`python3 tools/repo_guard.py tree` -> clean. The five candidate
lanes' own re-runs are pasted under "Wave 44 check (no stage added)"
above; there is no wave-44 gallery output to verify because no stage
was added.

Latest generated gallery: `build/w43-gallery-xp66/index.html`
(ignored build output only, regenerable, not staged; 159 embedded
captures across 15 labelled stages). Self-contained check: 159
`data:image/png;base64,` URIs, no `http://`/`https://` references.

## Coordination

The w17/w22/w24/w26/w29/w32-bridge-exit/w33-combat-observation/
w36-combat-reload/w38-gameplay-loop/w41-targeted-gameplay run trees
are published immutable output (their owners are DONE or
root-accepted) and are only ever read. Canonical library SHA remains
`7fcfcedf…8dd0e495` (restated from each run's own sealed artifact
manifest, including the combat run's own 389-entry seal and the
record's coverage in the run's 663-entry artifact seal, the w36 and
w38 reload runs' own 389-entry sealed manifests, and now the w41
run-3 run's own 389-entry sealed manifest with its 662-entry
artifact seal — restated "run's own seal", recorded, not
live-reverified beyond hash equality). `w41-targeted-gameplay` is
DONE/terminal with all three authorized bounded runs consumed and no
further boot; this task re-ran only its read-only `verify.py`. Per
the wave-43 roster `w43-xp66-reload` is the sole boot owner of any
XP66 fresh reload — until its final verified record exists, this
gallery claims no reload of the XP66 save and no newer boot status;
this task runs no guest, boots nothing, mutates no seal, generates
no image, and duplicates none of their work; it only restates their
published files verbatim. The wave-44 lanes (`glm2-apple-shell`,
`glm2-asset-census`, `glm2-audio-evidence`, `glm2-boot-mining`,
`glm2-difftest-scale`, `glm2-import-census`) were likewise only ever
read (their published JSONs probed through the unchanged tool, their
published fixture binary and censuses re-run read-only); none of them
stages here — see "Wave 44 check (no stage added)" above — and the
wave-44 check changed no tool, no test and no lane file: its only
outputs are this doc's wave-44 paragraphs plus the expansion status/
outbox under `docs/fleet/` and ignored scratch under
`build/glm2-gallery-expansion/`. No shared runtime/save-parser/adapter
edits, no git writes, no installs; no compiler was needed
(stdlib-only tool), so no nice-10 build lane was consumed beyond a
nice'd one-shot gallery generation and the one nice'd read-only
owner verify re-run.
