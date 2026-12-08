# BOOT_INVENTORY_RESUME — the cancelled integr-A bounded resumption (wave-44)

Status: root-reviewed 2026-10-11, lane `boot-inventory-resume`, starting
baseline `142e8f78`. integr-A ("BOOT_INVENTORY.md: boot/runtime lane state") was
cancelled pre-landing (FLEET_WAVE44); this lane completed its useful
bounded piece — **exact artifact identity + reproducible invocation,
read-only**. No boots, builds, extraction, or whole-binary analysis were
run. Root independently confirmed the three headline hashes. Private
verification log: `build/boot-inventory-resume/{CHECKS.md,identity.json}`.

## 1. The current boot artifact identity (verified by hashing + preserved manifests)

| Role | Path | Size | sha256 |
|---|---|---|---|
| Guest image | `priv/game/1.14b/PC/Game.exe` | 3,590,120 | `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178` |
| Lifted library (frozen) | `build/game/libgame114b.a` | 55,836,248 | `c4b272536294c60767f48ce2f0037a169622c1a5c3ea991b450b776b64ccbea1` |
| Boot-stage metadata | `metadata/boot/boot_path.toml` | 18,196 | `bbffc2121baabf25df66843eb0bb450fec623a50705ecc23c53981ff35a8bfe9` |
| Required imports | `metadata/boot/required_imports.txt` | 7,983 | `26a85565d98ef11f89031478b312dd25253e665da6c1859656ae07becb620df2` |
| Import contracts | `metadata/win32-import-contracts.json` | 444,410 | `9ab71d7a9924c42364cfdb9ae400d9afdfd237f08e7e00f759560f9041ef802c` |
| Guest locale data | `build/boot-lead/install-1.14b/D2.LNG` (from `priv/game/1.14d/D2.LNG`) | 1,536 | `443b06d96aea1465b43f25c7921c9e4ea5ee391fed79108b461e232321f77433` |

- The archive hash equals `contracts_reseal.after_library_sha256` in
  `build/game/build_report.json` — the live archive IS the post-reseal
  state (contracts.o replaced over the preserved base; 78 members,
  `ar t` count verified; catalogue sha in the reseal record equals the
  current catalogue file's sha, 343 rows: 328 verified / 15 partial /
  0 unverified; the count is pinned by
  `tests/glm_wave1/abi_contract_test.py:86`).
- **The six selected retained boots across three landed lanes
  (impl-contracts ×2, impl-walkfix ×2, impl-savepos ×2) froze the
  identical identity**: image `0680e266…`, lib `c4b27253…`, 77 frozen
  inputs per run, `tree_stable=true` ×6, preflight **334/334
  unbound=0** ×6 (re-read from each report.json, not lane prose).
  22 lane rows, 21 linked (incl. audio_deferred, ijl11, kernel32_diag,
  kernel32_filetime, kernel32_rsrc).

## 2. Frozen build vs current HEAD — exact limits

1. **What a boot freezes.** Each `run_boot.py` run copies every input it
   will read into `<out>/inputs/` (one read per file; bytes hashed = bytes
   copied), builds the probe from that copy, and re-hashes the live tree
   afterwards. So a boot = **frozen lifted corpus (`libgame114b.a`,
   last touched 2026-10-10 15:31) + the LIVE `runtime/` + `platform/` +
   adapter sources at boot time**. `tree_stable=true` means the tree did
   not change *during the run*; it does NOT mean HEAD equals the boot-time
   sources forever. Any later edit to `runtime/src`/`runtime/include`
   changes the next boot's linked adapters while the archive stays put.
2. **A plain build from HEAD does not reproduce this archive today.** `build/ghidra/`
   (canonical pcode + game114b_gaps.jsonl) is deleted and
   `build/game/obj/` holds cache manifests but zero `.o` files. A plain
   `make game` would silently DROP the bounded overlay: the current
   archive = base + w22 bounded overlay (2 replaced + 1 added member) +
   contracts.o reseal. `build_report.json rebuild_note` names the exact
   supplements any future full regeneration must include (canonical gaps
   AND 7 `recovery/*/decoded.jsonl` — all 7 dirs verified present under
   `build/game/recovery/`, plus `build/game/src/contracts.c` and the w22
   frozen manifest/base report at their recorded paths).
3. **Older frozen evidence binds older archives.** `build/w12-boot/
   manifest.json` and `build/game/proof_report.json` (the `m1_proof`
   three-chain deterministic proof, status=pass) bind libgame
   `aa714de2…` — a pre-overlay lineage. Those conclusions do NOT
   automatically carry to `c4b27253…`; the current chain is the w12-era
   base → `3ca5d9ca…` (base at w22) → `7fcfcedf…` (post-w22 overlay) →
   `527cdcff…` → `c4b27253…` (post-reseal, current), per the preserved
   reports. `m1_proof` is therefore stale as a current-archive proof.
4. **Data bulk is manifest-provenance, not guaranteed on disk.** Per
   FLEET.md 5b, hashes in manifests are the provenance; guest sandbox
   copies are reflink clones of the priv/ originals (priv/ is untouched
   by boots).

## 3. Effective data identity + precedence

The guest install every recent boot mounted is
`build/boot-lead/install-1.14b/` (assembled once by `run_boot.py
prepare_install()`, re-verified against its `MANIFEST.json` on every
run):

- **Base data (10 MPQs)**: reflink copies of `priv/game/1.14d/*.mpq` —
  which are the **1.14b installers' files** (the 1.14d patch only
  rebuilds `patch_d2.mpq`, per the runner's own provenance comment).
  Hashes identical to `priv/game/1.14d/MANIFEST.txt` rows (e.g.
  d2data `99e53768…`).
- **Patch layer**: `patch_d2.mpq` **3,915,305 B, sha `81470b76…`**,
  extracted from `Diablo.II.Lord.Of.Destruction.v1.14b/Installer
  Tome.mpq:Common\patch_d2.mpq` (external pack dir, digest-pinned in
  `run_boot.py PATCH_D2_114B`; extraction refused on mismatch).
  **Precedence: the 1.14b patch layer is the highest-precedence data
  these recorded install profiles use.** The 1.14d `patch_d2.mpq` (`918ab736…`, 24,695,068 B)
  sitting in `priv/game/1.14d/` is not installed in these six recorded boots.
- **Locale**: single `D2.LNG` (1,536 B resource-only PE32 DLL, zero
  imports, mapped flag-2 as data) — see §4.
- **Executable code vs assets**: the guest install contains **no native
  DLLs at all**. The only original executable is the Game.exe image
  itself (1.14b is monolithic). binkw32/SmackW32/ijl11 in priv/ are
  never installed; their surfaces are runtime adapter lanes linked into
  the probe. `priv/game/1.14b/PC-100x/` (DLL-era Storm/Fog/D2*) and
  `priv/game/1.14b/MAC/Diablo II` are reference corpus only, not boot
  dependencies. Sandbox copies are reflinks — guest writes cannot reach
  `priv/`.

## 4. Locale uncertainties (stated honestly)

- One locale artifact exists on the effective path: `D2.LNG`
  `443b06d9…`. Its own provenance inherits the 1.14d pack caveat (see
  §5) — it came from the pack tree, and its MANIFEST row matches, but no
  independent locale manifest asserts which retail language build it is.
- The boot's registry seed sets no language key; the effective language-selection algorithm was not independently
  established by this inventory. D2.LNG alone does not prove the locale
  of all MPQ strings or loose-file overrides.
- In-world strings observed in evidence (menu, automap labels
  "Rogue Encampment/Blood Moor … EXPANSION", WARRIV hover) are
  consistent with a US-English install, but that is an observation, not
  a provenance proof.
- No second-language .lng pack was identified in this bounded inventory.

## 5. 1.14b proof vs 1.14d target

- **These six integrated boot reports use the 1.14b PC image**
  (`0680e266…`). The import catalogue scopes its observations to that
  image. The broader differential corpus also contains 1.14d Game.exe
  and DLL-based reference families; use each family's exact module hash,
  not this boot inventory, to identify its baseline.
- **The product target is 1.14d** (ARCHITECTURE §3). `priv/game/1.14d/
  Game.exe` exists (3,618,792 B, `631066c1…`, matches its MANIFEST row)
  but these reviewed integration reports do not boot it. Its manifest header states in
  its own words: *"Candidate Diablo II LoD tree; complete patched-data
  provenance remains unverified. Game.exe corrected from independently
  matching native C and corrected Python full payload."* The 1.14d
  image is therefore a reconstructed/corrected artifact, not yet an
  independent oracle. The 1.14b→1.14d executable delta is unproven.
- Registry/launcher note: `Diablo II.exe` is byte-identical in both
  trees (`84ff0fb3…`) but is not part of the boot path either.

## 6. Reproducible next-boot recipes (verified fields; no boots run by this lane)

Shared: `nice -n 10`, unique `--out` per run, `--install-data auto`
(reuses/re-verifies `build/boot-lead/install-1.14b`; needs `priv/game/
1.14d/` + the external pack tome, overridable via `D2R_PACK_DIR`).
Boot ownership: exclusive boot experiments belong to the waypoint lane
(waypoint_resume); root owns the checkpoint — coordinate before booting.

A. **Create smoke (39 steps, no seed)** — as landed by impl-contracts ×2:

       nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 65 \
         --install-data auto --input metadata/boot/single-player-create.txt \
         --out build/<you>/boot-create

   Expected (verified in both recorded runs): build ok 0 warnings, 21
   lanes linked, preflight 334/334, input 39/39 steps, stage frame_loop
   #30, last shot present≈888, final presents ≈1300–1334 (frame jitter,
   same class), plan status blocked rc=4 (watchdog — the designed end
   state), runner exit 0, `FleetHero.d2s` 335 B, Rogue Camp + WARRIV
   world render (shot 05).

B. **Blood Moor crossing (228 steps, needs a seeded 980 B hero save)** —
   as landed by impl-walkfix ×2 and impl-savepos run1:

       nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 260 \
         --install-data auto --state-dir build/impl-walkfix/seed1 \
         --input metadata/boot/single-player-walkfix-route.txt \
         --out build/<you>/walkfix-run

   Expected (verified in the reports): preflight 334/334, 228 input
   steps, ~30 shots, shot 25 automap "Blood Moor … EXPANSION", SAVE AND
   EXIT rewrites the sandbox d2s, final presents ≈3414, rc=4. Reusable
   seeds on tree: `build/impl-walkfix/seed{1,2}` (980 B saves,
   `d20cd68f…` / `15438e06…`). Fresh-seed chain from scratch: run A,
   then a route boot whose SAVE AND EXIT produces the 980 B state in the
   run sandbox; copy that sandbox's `Diablo II/Save/` into a new seed
   dir.

C. **Reload probe (49 steps, seeds the mid-moor save)** — as landed by
   impl-savepos run2: copy a crossing run's post-save sandbox state into
   a seed dir, then:

       nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 120 \
         --install-data auto --state-dir build/impl-savepos/seed2 \
         --input metadata/boot/single-player-savepos-load.txt \
         --out build/<you>/savepos-reload

   Expected (verified): the guest GENERIC_READs the seeded `08445b3b…`
   d2s byte-identically, reloads AT THE CAMP (shot 06 automap "Rogue
   Encampment", Warriv/Charsi/Gheed/Kashya in frame), rc=4 end state.

Root checked that both retained seed1 and seed2 currently contain the same
`08445b3b…` d2s; recipe C names seed2 to follow the recorded reload lineage.

Caveat: report.json records the inner probe argv, timeout_s, install
state_files, and frozen-input hashes but not the runner argv literal;
the recipes above are reconstructed from those recorded fields and match
every one of them (timeouts 65/260/260/120; seeding lists as recorded in
`runs[].install.state_files`).

## 7. Missing dependencies and gaps (honest)

1. No preserved hash manifest for the `priv/game/1.14b/` tree itself —
   its identity rests on hashes recorded in run reports and
   `proof_report.json` (stable across every recent boot).
2. `priv/game/1.14d/` provenance is self-declared incomplete (its
   MANIFEST header); the 1.14d Game.exe is corrected/reconstructed and
   not exercised by these integration reports — the 1.14d milestone lacks an independent executable
   oracle.
3. No retail-written reference `.d2s` on tree (impl-savepos's named
   follow-up; needs a user-supplied retail save).
4. The frozen archive is currently unreproducible from a plain build
   (see §2.2); this inventory does not establish whether other private lift copies
   survive. Preserve `libgame114b.a` and its recorded supplements.
5. `build/game/proof_report.json` / `m1_proof` bind the stale
   `aa714de2…` archive — do not cite them as current-archive evidence.
6. `--install-data auto` reassembly depends on the external pack dir
   (`D2R_PACK_DIR`, default `/data/d2-recomp-priv/pack`) —
   present today; the digest pin makes drift fail loudly.
7. Runner argv literals are not recorded in report.json (reconstructed
   recipes, §6 caveat).
8. Locale: §4 — no independent locale provenance for D2.LNG.

## Verification

All checks and pasted outputs: `build/boot-inventory-resume/CHECKS.md`
(hashes C1–C2, install manifest C3, six-boot identity C4, catalogue C5,
lineage C6, save chain C7, existence C8, timings C9). Read-only lane:
`make poc test runtime` and boots were NOT re-run here; the gates cited
are those recorded by the three landed lanes and re-confirmed from their
preserved reports (preflight/inputs/tree_stable re-read this lane).
