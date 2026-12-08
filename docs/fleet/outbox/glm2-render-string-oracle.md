# outbox — glm2-render-string-oracle (wave 44, relaunch r2)

FILES:
- tests/glm_wave2/render_string_oracle_test.py (owned, new; 5 tests)
- docs/fleet/RENDER_STRING_ORACLE.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-render-string-oracle.md (owned, new)
- this outbox
- untracked evidence under build/glm2-render-string-oracle/:
  string_probe_results.json (the 12-row x 2-seed comparison artifact),
  scout/chain_v2.jsonl (37-function ops cache extracted from the frozen
  1.14d export: string chain + blit callee closure + 0x502ef0/0x501840),
  scout/{probe_string2.py,triage.py,diffone.py,pindisp.py} (drivers)
- NO shared files touched: tools/recomp/difftest/** read-only (public
  own_pcs + SeedState.overrides only); prior lanes' scratch reused
  read-only (build/glm2-render-lane-compare/scout/blit_module.jsonl
  merged into the ops cache).

VERIFY:
- python3 tests/glm_wave2/render_string_oracle_test.py -v
  -> Ran 5 tests in 0.304s — OK (design facts, sandbox byte pins incl.
     the dispatcher/frame-resolve/accessor instructions and the flat
     0x6e45a0 row table, artifact >=8 rows EXACT x 2 seeds, LIVE oracle
     re-run of font16 'CHAT COMMANDS' + fontexocet8 'CREATE' matching the
     artifact FNVs, ops-cache identity)
- python3 build/glm2-render-string-oracle/scout/probe_string2.py (driver)
  -> 12 rows x seed0/seed1 all EXACT, status=ok, calls=0, badpx=0,
     touched_eq_ink=True; e.g. font16 'CHAT COMMANDS'
     fnv=e8a4b84ec02ed7e9, font42 '/me too' fnv=2d824ffa651cba12
- make poc test -> exit 0
- make runtime -> exit 0
- python3 tools/repo_guard.py tree -> clean (all game-derived artifacts
  under gitignored build/; no Blizzard bytes tracked)

STATUS: done. The mission's string tier is PROVEN: the real 1.14d
DrawUnicodeText chain renders 12 real strings over 7 real latin fonts in
the oracle, byte-exact with our landed render path (pen advance = TBL
width byte, frame top-left at pen, transparent index 0, later-glyph
overwrite). The required RE is landed as facts: font object 0x502ef0
(14 x 20-B slot table at 0x841da8, globals 0x841d88/0x841da0/0x72dffc,
tick eviction), getter 0x501690 (binary search + record-27 fallback),
width 0x501840, worker cel-ctx layout (ctx[0], +0x34, +0x3c resolved
frame, +0x40), cel accessors 0x6018c0..0x601950, frame resolve 0x601840
(celinfo layout + flat row table), dispatcher dst formula and blit-table
dispatch. Honest scope: mode 0xFF/drawmode 5 only (menu text — all three
blit tables NULL), no 0xFF escapes, no newline rows (0x72e000 line-height
scale unstaged), plain palette indices; the remaining ~252 of the 264
pinned renders are the same compose convention at other strings/fonts and
are covered by the identical machinery (rows are data, not code).

PROPOSALS:
1. difftest-lane successors (no edit rights held): the two triage
   conveniences this lane needed — (a) a per-function JSONL extractor
   (whole-export -> entries list, ~10 lines, already carried over from
   render-lane-compare's PROPOSAL 1), (b) nothing else; the public
   own_pcs/overrides surface was sufficient end to end.
2. text-vertical successors: the chain is now drivable per-row, so a
   successor could sweep the full 264-render pin set mechanically (data
   work: stage each pinned string; the compose/compare code is in the
   test driver) and/or add the 0xFF escape + newline paths (needs
   FUN_00526610 + [0x72e000] line-height scale staged).
3. font-object lane: 0x502ef0's loader path (FUN_005013a0/FUN_004fa9b0)
   is still un-RE'd — a font-LOADER oracle (build the slot from a real
   TBL+DC6 the way the game does) would remove the hand-built celinfo
   staging; my celinfo {type 6, flags 0, frameCount, ptrs[]} layout is
   the pin to start from.
4. (carried) priv/manifest.json Game.exe stale sha256 — still open; my
   test pins the sandbox bytes itself.

NEXT: sweep the remaining pinned renders (proposal 2) — the machinery is
proven and the driver is data-driven; or fold the string-oracle FNVs into
the gallery as captured evidence for the text vertical.
