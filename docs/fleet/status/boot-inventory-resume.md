# boot-inventory-resume — status

Current task: DONE — the cancelled integr-A bounded piece (read-only
boot-artifact inventory), wave-44, HEAD 142e8f78.

## Verified headline (all re-read from preserved bytes/reports this lane)

- Current boot identity ×6 boots (impl-contracts ×2, impl-walkfix ×2,
  impl-savepos ×2): image `priv/game/1.14b/PC/Game.exe` 3,590,120 B
  `0680e266…`; lib `build/game/libgame114b.a` 55,836,248 B `c4b27253…`
  (== contracts_reseal.after_library_sha256; 78 members, contracts.o
  present); 77 frozen inputs/run, tree_stable=true ×6, preflight
  334/334 unbound=0 ×6; catalogue `9ab71d7a…` = reseal catalogue sha,
  343 rows (328 V / 15 partial / 0 unverified), test pin 343.
- Effective data: `build/boot-lead/install-1.14b/` — 10 base MPQs
  reflinked from priv/game/1.14d (= 1.14b installers' files) + D2.LNG
  `443b06d9…` + 1.14b patch_d2.mpq 3,915,305 B `81470b76…` (tome-
  extracted, digest-pinned). The 1.14d patch_d2.mpq `918ab736…` is
  never mounted. Guest install has zero native DLLs.
- Frozen-vs-HEAD: boot = frozen archive + LIVE runtime/platform at run
  time; archive not regenerable from a plain build today (build/ghidra/
  deleted, obj/ empty, rebuild_note supplements all present under
  build/game/recovery/). w12-boot manifest + proof_report bind stale
  `aa714de2…` — pre-overlay lineage, not current evidence.
- 1.14b proof vs 1.14d target: the six reviewed integration boots use 1.14b
  `0680e266…`; 1.14d Game.exe `631066c1…` matches its manifest row but
  the manifest self-declares unverified provenance + a corrected
  Game.exe; not booted by these reviewed runs; independent full-game 1.14d parity remains open.
- Locale: single D2.LNG, provenance inherits the pack caveat; no
  language key seeded; US-English rendering is observation, not proof.
- Save chain: impl-savepos seed == run2 sandbox save == `08445b3b…`
  (byte-preserving reload chain confirmed); walkfix seeds `d20cd68f…` /
  `15438e06…`.
- Runnable recipes (A create 39 steps/timeout 65; B crossing 228 steps/
  timeout 260 + seed; C reload 49 steps/timeout 120 + `08445b3b…` seed)
  recorded in docs/fleet/BOOT_INVENTORY_RESUME.md §6 with expected end
  states (rc=4 watchdog = designed end state).

## READY TO COMMIT

- `docs/fleet/BOOT_INVENTORY_RESUME.md` (new, complete)
- `docs/fleet/status/boot-inventory-resume.md`

Private evidence stays ignored and must NOT be committed:
`build/boot-inventory-resume/{CHECKS.md,identity.json}`.
Root corrections in the public inventory supersede broader claims in the
private draft summary (especially whole-corpus patch identity and uniqueness).

## Verify commands

    sha256sum build/game/libgame114b.a priv/game/1.14b/PC/Game.exe priv/game/1.14d/Game.exe
    # expect c4b27253… / 0680e266… / 631066c1…
    ar t build/game/libgame114b.a | wc -l                      # 78
    python3 -c "import json;r=json.load(open('build/impl-savepos/run1/report.json'));print(r['provenance']['inputs'],r['tree_stable'])"
    # 77 True
    grep -c verified <(python3 -c "import json;print('\n'.join(x['status'] for x in json.load(open('metadata/win32-import-contracts.json'))['contracts']))")

No boots, builds, extraction, git writes, or non-owned file edits by
this lane. Boot ownership stays with waypoint_resume; root owns the
checkpoint. Caveats: runner argv literals not in report.json (recipes
reconstructed from timeout_s + install.state_files + frozen hashes);
priv/game/1.14b has no preserved manifest; D2.LNG locale provenance
unverified; no retail reference .d2s on tree.

NEXT: only if chartered — an independent 1.14d oracle (boot or byte-prove
the corrected Game.exe) is the largest identity gap; otherwise this
inventory is complete for the integration plan's needs.
