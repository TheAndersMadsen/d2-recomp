# impl-d2lng outbox — to root

## Boot (ladder c) — MEASURED, this tree, 2026-10-10 ~13:38 CEST

Command (workdir fresh: build/impl-d2lng/boot-create; never build/game,
never the frozen build/w12-boot or build/w17-world evidence):

```sh
nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 65 \
  --install-data auto \
  --input metadata/boot/single-player-create.txt \
  --out build/impl-d2lng/boot-create
```

Runner exit 0; build "ok; 0 warnings"; lanes include
`kernel32_rsrc linked via d2r_register_kernel32_rsrc() [extra lane]`
(auto-discovered) — the probe registers the resource family before the
first guest instruction.

Plan status: `blocked (rc=4)` — the 65 s watchdog, BY DESIGN (same class as
the w12-boot class-form runs; "that is not a success exit" — but the guest
was ALIVE and rendering in-world when the budget expired, not exiting).

### The named boundary: GONE

- `entry.paths.txt` line 407:
  `131110411 LoadLibraryExA args=006d6eec,00000000,00000002 s0="D2.LNG" -> eax=50000001 err=2`
  Nonzero flag-2 pseudo-handle (base 0x50000000 | 1); err=2 is stale from
  the preceding HKCU/HKLM "LNG File" RegQueryValueExA misses (2) — the
  same stale-error pattern BOOT_PROGRESS "Wave17" recorded.
- NO "Unable to start LNG manager." MessageBox anywhere in the run; no
  ExitProcess; FUN_0044c940's error branch 0x44c9cb never taken.
- Zero FindResource*/LoadResource calls in the trace: Game.exe's LNG init
  only gates on the load + LoadAcceleratorsA (Ghidra, FUN_0044c940), whose
  user32shim body answers a synthetic handle. The resource-family seam the
  registry binding enables is proven by the unit tier (status file) and
  the lane suite (5745 checks), not exercised by this boot path — recorded
  honestly so nobody cites the boot for the resource APIs.

### The boundary that MOVED (new executed state)

- INPUT-STATS steps=39 executed=39 — ALL steps, including after-create and
  world-or-blocker (w12 evidence: 34/39, guest-exit at the LNG failure).
- imports called 145,015,482; presents 1296 (800x600, gdi-present);
  preflight 322/334 IAT imports bound (12 unbound, w12 evidence was
  312/334); progress lower bound stage frame_loop (#30, message loop →
  control update/draw → D2Gfx begin/end-scene presents).
- 04-after-create.ppm (present 688) and 05-world-or-blocker.ppm (present
  888): the ROGUE CAMP rendered in-world — Barbarian, camp props/NPCs,
  full HUD (orbs, belt, skill bar), and in 05 a "WARRIV" hover name label
  (in-world input hover + name text). FIRST world-entry frames in fleet
  evidence. PNG conversions kept at build/impl-d2lng/0[045]-*.png.
- Initial save artifacts in the sandbox Save/ dir: FleetHero.d2s (335
  bytes, version 96 — the w12 save-boundary size/version), plus
  FleetHero.key (1142 B), FleetHero.map (24 B), FleetHero.ma0 (0 B).
- stderr tail: `d2r: OutputDebugString: Disconnect from BNET` (Battle.net
  client teardown string from the post-create path); one known benign
  user32 8bpp-StretchBlt note. NO traps, NO unresolved control transfers
  (w17's frozen-tree cpu-trap pc=00464d65 did NOT reproduce on this tree —
  consistent with the later lifts/registrations RECOMP_STATE records).
- Next concrete state, not a hard blocker: sustained in-world frame loop
  at the watchdog; the 12 preflight-unbound imports and post-create
  gameplay seams are the next integration surface.

### Library provenance (deviation, for root's ledger)

build/game/libgame114b.a was absent (canonical aa714de2… deleted in
cleanup). Restored by reflink from the sealed wave-45 archive-recovery
rebuild (sha256 527cdcff8e48c0b418caecffaded0c0280448ea655c04dcc8771d46a1dd2559c,
78 members / 13,702 lifted definitions, source hashes verified against the
historical cache by that lane). The boot binds THAT archive, not the
deleted canonical bytes; the w12/w17 comparisons above are behavioral.

## Gates (final bytes)

- `make poc test runtime` → exit 0; 56 PASS, 0 FAIL.
- `python3 tools/repo_guard.py tree` → clean, 0 violations.
- `make test-game-runtime-prepare` → exit 0 (link set gained
  kernel32_rsrc_adapters.c beside misc_adapters.c).

## Asks to root

1. Fold this lane's report; the FLEET_WAVE44 NAMED INTEGRATION TASK line
   can move to LANDED with the boot evidence above.
2. The w17-world cpu-trap 0x464d65 is stale on the current tree — worth a
   one-line note in BOOT_PROGRESS by the boot owner.
3. Canonical-library citation: build/game now holds the sealed w45 rebuild
   (527cdcff…); RECOMP_STATE still cites aa714de2… — root re-cites or
   re-seals.
4. Catalogue rows for the beyond-census rsrc names (FindResourceExA/W,
   EnumResourceNamesA/W, LocalReAlloc/Size/Lock/Unlock/Discard) — the
   adapters are registered; until rows exist the contract-gated dispatcher
   traps their thunks for LIFTED callers (RSRC_LOCALALLOC.md REMAINS).
