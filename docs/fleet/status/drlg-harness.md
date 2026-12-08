# drlg-harness — wave 10

State: native Rogue Encampment layout matches regenerated libd2; extending to
full Act I, presets and collision (2026-10-07 16:19 UTC).

Read `docs/FLEET.md`, `docs/FLEET_WAVE10.md`, `docs/fleet/README.md`, and
`docs/research/prior-art/reimplementations.md` in the requested order.
Ownership is limited to the four harness deliverables and this agent's
status/outbox. Build outputs will be private under `build/drlg-harness/`.

Last verified observations:

- `pwd`: `/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284`.
- `ls build/game`: the translated `libgame114b.a` is available read-only.
- `ls metadata/names`: directory absent at initial inspection.
- GFX/Storm status files absent at initial inspection; inspecting the common
  `boot_probe.c` / `run_boot.py` machinery instead.
- Initial `grep -n "TO drlg-harness" docs/fleet/outbox/*.md`: no requests.

## READY TO COMMIT

None yet; harness and runner remain private drafts while output validation is
being completed.

## New verified results

- Private draft `nice -n 10 python3 build/drlg-harness/draft_runner.py`:
  `probe-2bby8rek` compiled with gcc `-Wall -Wextra -Werror`; CRT, translated
  Storm archive opens, D2Lang, full DATATBLS and DRLG level 1 all return.
- Independent ctypes call into freshly built libd2 regenerated Act I seed=1,
  Nightmare. Compared native level-1 room tuples (x,y,w,h,type,preset type,
  picked file): **35 vs 35, all equal**. This proves room layout for that one
  level; collision/presets/full-act equivalence not yet claimed.
- Native 1.14b RNG, seed=1: 32/32 stored states and EDX:EAX match an independent
  Python recurrence.
- Found input-data issue: `priv/game/1.14d/patch_d2.mpq` contains a bad
  patchstring.tbl CRC. Translated read equals tools/mpq.py extraction, and
  translated CRC equals binascii.crc_hqx. Both see 0x90d6 vs stored 0xf840.
- Extracted intact original 1.14b d2data/d2exp/patch_d2 from user's installers
  to `build/drlg-harness/assets114b/`; full native table init then succeeds.
  No user archive was modified. Evidence/requests in this agent's outbox.
- libd2 built privately with official Zig 0.16.0, `-j2`, ReleaseFast, no
  changes to reference checkout; C ABI 5 returns 39 Act I levels.
