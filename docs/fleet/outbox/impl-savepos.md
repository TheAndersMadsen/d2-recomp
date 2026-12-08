# impl-savepos — the d2s position-encoding probe (wave-44)

Status: LANDED 2026-10-11. **The v96 d2s format encodes NO walked
position — not in ours, not in retail.** The probe pair proves the
consequence end-to-end, and the finding UPGRADES the prior lane's
save-surface bound: camp-spawn reload is retail behavior, not a writer
defect. Root read both decisive shots.

## The format truth (per source, recorded in the doc)

The v96 d2s header (1.10–1.14d) has **no tile x/y field at all** —
position state = per-difficulty **act** bytes at 0x0A8 (bits 0–2 act,
bit7 active), quest act-travel shorts (quest block +14/+30/+46/+56),
the waypoint mask (0x279 "WS", 5 B bits per difficulty), merc state
(0xB1–0xBE), the NPC record (0x2CA). The 0x40/0x42 "tile x/y" folklore
is refuted by bytes: that region is the hotkey u32 array
(`FF FF 00 00` = unassigned sentinel 0x0000FFFF in every save,
position-independent). Sources: tree `docs/reversing/D2S.md`;
krisives/d2s-format @ `ab63360`; nokka/d2s @ `426ae71`; trevin's
v1.09/v92 doc — no position field even in v92. **No retail-written
.d2s exists on the tree** — all fixtures (w28 ×6 980 B, w24 ×3 335 B,
w51, w15) are runtime-written (w24 lineage); the retail reference is
named as follow-up.

## The probe pair (2 of ≤4 boots, load-checked)

- run1 — the walkfix crossing route VERBATIM from a fresh stage-1
  seed: all 30 shots to presents=3414 (the proven watchdog end state);
  automap **"Blood Moor v1.14s EXPANSION"** (shot 25); in-world SAVE
  AND EXIT rewrote the sandbox d2s (`08445b3b…`) with the hero deep in
  the moor.
- run2 — reload of THAT save: the guest enumerated
  `\Diablo II\Save\*.d2s` and GENERIC_READ the d2s (paths lines
  345/363 — read, not ignored); the d2s byte-identical through the
  reload; **spawn evidence: hero at the camp fire (Warriv/Charsi/
  Gheed/Kashya in frame), automap "Rogue Encampment v1.14s EXPANSION"**
  (png2/06); an aliveness walk pulls Warriv's greeting dialog — a live
  session.

**Hypothesis confirmed and upgraded: the camp-spawn reload is retail
behavior.** The impl-actexit save-surface bound and the
INTEGRATION_STATE "RESTORED (core)" caveat resolve as retail-accurate:
reload-to-act-town-entry is what 1.14b/d itself does.

## The precise delta

Across saves written at spawn / bridge-head / mid-Blood-Moor (765-byte
header + body, 980 B total): **only** checksum 0x0C–0x0F (4 B),
timestamp 0x30–0x31 (2 B), and 8 per-item bytes (0x34A stride 14,
simple-item record pitch) change. Our writer (`runtime/src/d2s.c`
`write_header()` :1052, `d2r_d2s_save()` :1364, `fix_checksum()` :71;
struct `d2r_d2s.h` :139 — no position field exists) is exactly as
(non-)encoding as retail v96: **format delta for position = zero**.

Watch items for act-travel: 0x0A8 act bits (today always `80 00 00`) +
quest travel shorts + the waypoint mask.

## Proposals (in docs/fleet/SAVE_POSITION_ENCODING.md)

- P0 parity = recommended NO-change (we already match retail).
- P1 sidecar `.pos` = the minimal zero-divergence writer change if
  beyond-retail position persistence is ever chartered.
- P2 spare-bytes at 0x0BF/0x34 = NOT recommended without a
  retail-host test.

## Files

- `docs/fleet/SAVE_POSITION_ENCODING.md` — the design doc (format
  truth w/ sources+commits, tree fixture bytes, writer citations,
  probe-pair evidence, the precise delta, proposals).
- `metadata/boot/single-player-savepos-load.txt` — the data-only
  reload probe script.
- `build/impl-savepos/` — seed1/seed2 (fresh + post-save saves),
  run1/run2 workdirs, png1/png2 (the decisive shots).

## Verification

`make poc test runtime` exit 0 (d2s_test 199/0, itemdb 119/0, mixer
7295/0, touch_cursor 34779/0, …); tools/repo_guard.py clean; no
runtime source edits; no git commands; reference saves read-only.

## NEXT

1. Byte-compare a **retail-written 1.14b/d reference save** at
   0x0A8/0x14F/0x279 (closes the one assumption the doc names) —
   requires a retail save supplied by the user.
2. Make 0x0A8 act bits + quest travel shorts + the waypoint mask the
   **acceptance criteria** for the act-travel milestone (the integr-W
   chain).
3. If beyond-retail position persistence is chartered: implement P1,
   gated on a boot-probe pairing per the doc's §6.
