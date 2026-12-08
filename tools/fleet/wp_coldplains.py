#!/usr/bin/env python3
"""wp_coldplains.py — the Cold Plains claim driver (the game-control API).

The witnessable waypoint milestone (RUN3_SESSION + GAME_CONTROL_API):
the Rogue Encampment waypoint's act-I bit0 is pre-set in seed11 and
rewritten by ANY in-world save (the run55 control), so it can never
witness a claim. Cold Plains (act-I bit1, 0x00000002) is 0 in BOTH
seeds — activating it flips bit1 0->1 in the saved .d2s, a change no
control reproduces.

The claim chain, every link already run-verified (runs 44-54):
  - walk_to(wx,wy)      the closed-loop walker (the game's own
                        pathfinder; position readback through the game's
                        unit accessors; the hover guard keeps click
                        pixels off unit sprites)
  - the census          the CLIENT UNIT HASH at 0x79def8 (bucket =
                        (id&0x7f)+type*0x80 dwords; record +0x00 type,
                        +0x04 classid, +0x0c id, +0x2c path, +0xe4
                        next), type-2 chains; a waypoint = classid in
                        the Objects.txt waypoint set. The town's Rogue
                        Encampment waypoint is uid 10 at (5499,4689);
                        ANY OTHER waypoint-class unit = the discovery.
  - interact(uid)       callf 0x45bf40 0x13 pPlayer 2 uid (the queue
                        ARMER; works from any distance, run53) + the
                        frame-loop DRAINER (0x47d470; its walk-first
                        walks the hero to the stone and opens the
                        panel), explicit drain as the bounded escalation
  - the tail            the proven save-and-exit (ESC, click 355 255,
                        save-hash poll, one ESC+click retry — covers
                        panel-open and death-screen states alike)

The search (no retained Cold Plains coordinates exist —
docs/fleet/WAYPOINT_NEXT_ROUTE.md): a census-driven exploration ladder.
After EVERY leg it re-censuses: entering the Cold Plains (rooms
loading) puts new units — its waypoint — into the hash, and the
ladder yields to the claim the moment one appears.

Attach protocol (the run28 fix): gamectl/wp_claim read manifest.json
ONCE and refused when the guest pid was not yet up; this driver POLLS
for the manifest carrying a live pid (bounded 180 s) before opening the
fifo, so a concurrent boot+attach always lands inside the window.

Usage: wp_coldplains.py RUNDIR [--deadline 1450] [--claim-latest 1750]
                          [--no-tail]

v22 (2026-10-15, run79 — THE ROUTE, with THE POOL SOLVED): run78's
record: the v21 server boost EXECUTED END TO END — handle 0x0f8678e8
-> Game 0x7e17007c -> SERVER hero 0x7e132600 (type 0 id 1, distinct
from the client mirror 0x7e162600), 8 writes 14080->256000, and the
read-back SERVER hp 15205120/15205120 (59395/59395 — the server's
own recompute amplified the BASE write) with the client mirror
FOLLOWING (26627/59395) = ADOPTED. The hero NEVER DIED (no DEATH
line, no revive) — it absorbed hits at 26627/59395 all run. bit1
STILL CLEAR, but the cause moved for the first time since run61:
the direct-aim fence leg pinned at (5557,4783) — the documented
inner-fence band — for 45 minutes (jitter ladder + permissive dash
alike), and the stone leg reproduced the pin; no waypoint was ever
in census. --corridor-approach prefixes the resume with the
run61/69-proven corridor legs (LADDER[:8] = a01,a02,c01..c06,
ARRIVED 3/3 historically) so the two brief aims
(5714,5052)/(5714,5149) start from the face approach (5654,5054)
instead of a straight-line aim the pathfinder refuses at the fence.

v23 (2026-10-16, run80 — THE ANTI-CHASE AIM, fixes 1+2, smallest-first
separately committed): the run79 record is unambiguous — the hero held
(5538,4731) (= a01) for the whole budget while EVERY walk/dash click
re-aimed pixels like (5558,4730)/(5559,4729) and the pose never moved
once. THE V12 PERMISSIVE DASH MAKES THE PIN WORSE for ranged kiters:
a click pixel inside any monster's sprite body is an ATTACK-CHASE
order (the server-side hit test, not the client hover state), and a
chase into a KITING quill never closes. v23a (the server-hp truth):
hero_hp reads the SERVER unit's statlist first under --life-boost —
the run78/79 client mirror froze at the load-time recompute snapshot
(26627/59395 forever), which tripped the walk_to LOW-HP dash and the
leg-start gates on every leg. v23b (anti-chase aiming): before every
walk AND dash click, the census-projected monster sprites block their
body RECTS (x±30, y[-56,+14] around the projected ground anchor); a
blocked pixel re-aims laterally/stop-short to the first clean
candidate; with no clean candidate the walker HOLDS and clicks
nothing this try — never the attack-chase pixel. v23c (hover-grid
rework): the phase-A probe lattice goes dense+up-column 21-target,
the hover verdict needs only (type==1 AND id==uid) (the +0x1c flag
may sit 0 — the run79 log), the raw hover record is dumped on every
never-hovered miss, and the CHOKE_ZONE widens to cover the a01
straddle band (the run79 pin pose sat W of the old x-bound 5590).

v15 (2026-10-15, run72 — the twin-table probe, a recorded NEGATIVE):
--life-boost located the server unit in the STATIC twin hash 0x79d2f8
(FUN_0045f1f0, the same bucket walk as the client's 0x79def8; the
insert FUN_0045f2b0 / selector FUN_0045f250 route units by unit
flag). The live walk answered EMPTY for the hero (type 0, id 1) —
"SERVER unit NOT found in 0x79d2f8" — the boost skipped and run72
became another honest natural-pool ladder. The lead's ADDRESS was
wrong, not the campaign model.

v16 (2026-10-15, run73 — THE SERVER STATLIST IS REACHED): the Ghidra
session named the real server lookup. FUN_00550fc0(pGame, type, id)
is D2Game's GetUnitByTypeAndId (234 callers): the server unit hash is
PER-GAME — bucket = pGame + hashOffset[type] + (id & 0x7f)*4, records
+0x00 type / +0x0c id / +0xe4 next (the SAME UnitAny shape),
hashOffset table @0x6e23d8 = {player 0x1120, monster 0x1320, object
0x1520, tile 0x1720, item 0x1920}. And FUN_00551060 names the
client->server link: the CLIENT unit carries pGame at unit+0xA0
(gated on bit17 of unit+0xc8). The v16 write: pGame <- unit+0xA0,
walk pGame+0x1120+(id&0x7f)*4, match (0, id) -> the SERVER hero,
write the 1000-hp pool into ITS hp/maxhp in BOTH statlist arrays,
mirror the client chain for the orb, read back BOTH chains after 30
presents — client-follows-server = adoption. Re-applied after every
revive (a fresh game load = a fresh pGame and server unit).

v15-retained (the write flow): every write logged address-by-address
old->new raw; the leg-start HP gate guards the RESUME legs too.

v14 (2026-10-15, run70 — the SERVER-SIDE LIFE BOOST chosen over the
face fight / w-face bypass; RUN3_SESSION run69's named route):
  1. THE LIFE BOOST: at attach (and after every revive — a fresh game
     load respawns fresh stats), the hero's own hp/maxhp stat records
     are written to a 1000-hp pool THROUGH the proven accessor chain —
     unit+0x5c statlist, flags+0x10 bit 0x80000000 selects the FULL
     (+0x48) / BASE (+0x24) array, 8-byte {key,value} records keyed
     0x60000/0x70000 — the exact addresses the death detector already
     READS; only the value changes. The write is the same class of
     input as the AlwaysRun toggle (a hero-state input, not game
     logic): the bit flip, if it comes, remains the game's own
     waypoint-activation code path. EVERY write is logged address-by-
     address (old raw -> new raw) into the run record for honesty,
     with a delayed read-back proving whether the pool persists.
     If the hero still dies on a full pool, that is the client-mirror
     proof and the honest blocker for the campaign record.
  2. THE LEG-START HP GATE (the backstop): below 60% hp at a leg
     start, the adjacent pack is engaged (the bounded choke fight)
     BEFORE the march — run69's hero died 3/3 marching INTO the
     class-37 face pack at 15-18/55 hp; a leg never starts a march
     while already dying.
  3. THE SURGICAL RESUME LEGS: the f-legs (five small E steps then
     S) are replaced by run69's two aims — walk_to(5714,5052) [the
     stone's x ON the fence latitude, 31 subtiles E of run69's last
     alive pose] then walk_to(5714,5149) [the stone, 97 subtiles due
     S]. The proven corridor a01..c06 is kept verbatim as the
     approach (ARRIVED 3/3 in run69).

v12 (2026-10-15, the RUN66 RECIPE executed, RUN3_SESSION runs 56-66 +
'The v12 recipe'; reconciled from two concurrent implementation
drafts in this worktree — the corridor LADDER + the zero-gain
ESCAPE/death-probe legs, and the HP death detector + choke fight):
  1. the pixel clamp clears the HUD BUTTON ROW too — py <= 518
     (run66: v11's y<=540 bound sat ON the 528-552 button row; one
     click opened the inventory mid-ladder with zero keys ever sent);
  2. AlwaysRun is written ON at attach (1 @0x7986e8, the recipe's
     dash option) — the mouth pack at (5663,4743) fight-locked and
     KILLED run66; faster legs shrink the engagement window and every
     closed-loop re-aim is already a far-target chain step;
  3. THE CHOKE FIGHT: a zero-gain leg ending inside the corridor-mouth
     zone with live monsters adjacent gets bounded hover-verified
     ATTACK clicks (HP-guarded at 60%) then the DASH — the same leg
     target re-aimed with a PERMISSIVE hover guard (a monster under
     the cursor is ACCEPTED; the standing run order carries the hero
     THROUGH the pack, absorbing hit-recovery — open-ground
     micro-steps can never win a fight), then the generic ESCAPE leg
     (45 subtiles E above y 4800, N below — the moor E of the mouth
     is proven open, run60; run63 proved micro-jitters never leave
     melee range);
  4. THE DEATH DETECTOR: the hero's HP stat read at attach, after
     every leg, and on every zero-gain walk try (unit+0x5c statlist;
     the w33-combat-observation getter shape 0x6251d0: flags+0x10 bit
     0x80000000 selects the FULL array +0x48 else the BASE array
     +0x24; 8-byte keyed records; hp key 0x60000 shift-8; the setter
     REMOVES zero-valued records, so hp-absent-with-maxhp-present =
     the getter-defined zero — and the position accessors answer a
     CORPSE, so this read is the only honest death witness mid-run).
     A caught death revives via the proven tail ESC save-and-exit +
     the boot menu chain (alive in town in seconds, run56's tail),
     bounded 2 revives, the ladder restarting from its first leg in
     town; the ESC-twice town-pose probe stays as the secondary
     detector for a read that never answers.
The LADDER returns to run61's PROVEN corridor (a01/a02 then c01-c06
at x=5680 — the only route that ever reached the fence face alive,
every leg ARRIVED; v9-v11's deep-latitude a-legs dipped S into the
mouth pack and run66 died there) + the proven face E-march and the
W-fallback unchanged.

v14 (2026-10-15, the run69 verdict's surgical resume): --resume runs
EXACTLY the two-aim experiment (RUN3_SESSION 'RUN69', the v14 note) —
no camp walk, no ladder: walk_to(5714,5052) (the stone's x on the
proven fence latitude y≈5052), walk_to(5714,5149) (the stone, 97
subtiles due S), then the proven interact chain (claim(): the hover
grid class/uid verify + ARMER 0x45bf40 + DRAINER 0x47d470) and the
banking tail. The three honest outcomes are written down either way:
bit1 0->1 = the milestone; walkto refusing at x≈5700 = the final
terrain wall (the end pose + the face census are the refusal
evidence); threaded but unflipped = the hover/interact evidence.
"""
import argparse
import hashlib
import json
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gamectl import Driver, guest_alive, MANIFEST_PID, now

# pinned 1.14b (docs/fleet/GAME_CONTROL_API.md table)
GET_PLAYER_UNIT = 0x45F5F0
GET_UNIT_X = 0x456530
GET_UNIT_Y = 0x456560
QUEUE_ARM = 0x45BF40          # __fastcall(kind ECX, pPlayer EDX, type, uid)
QUEUE_DRAIN = 0x47D470        # __fastcall(pPlayer ECX); the frame-loop drain
VIEWPORT_Y = 0x79D290         # +0 = ViewportY, +4 = ViewportX
HOVER_STATE = 0x79EB00        # +0x00 id, +0x14 type, +0x1c active flag
HASH_BASE = 0x79DEF8          # client unit hash: bucket (id&0x7f)+type*0x80
OFF_CLIENT = 0x14             # pUnit+0x14 -> the player's client struct
OFF_QUEUE = 0x150             # client+0x150..0x15c: {queued,kind,type,uid}
INTERACT_KIND = 0x13          # the click path's kind (run47 live read)
# the Objects.txt waypoint class set (the RUN12 census; the run41
# descriptor scan confirmed the tokens) — ANY of these live = a waypoint
WP_CLASSIDS = (119, 145, 156, 157, 237, 238, 288, 323, 324,
               398, 402, 429, 494, 496, 511, 539)
TOWN_WP = (10, 5499, 4689)    # uid, x, y — the known Rogue Encampment unit
CAMP_WP = (5499, 4689)        # the proven walk_to target (the brief's step 3)
ARRIVE_TOL = 3                # the walker's arrival tolerance (subtiles)

# v12 pinned reads/writes (the RUN66 RECIPE; the w33-combat-observation
# record pinned the statlist shape read-only in the local Ghidra corpus):
ALWAYSRUN = 0x7986E8          # write u32 1: the hero RUNS (the choke dash)
PPLAYER_GLOBAL = 0x79EAF8     # GetPlayerUnit's backing global (0x45f5f0
                              # is `return DAT_0079eaf8`) — a read
                              # replaces the callf in the cheap HP poll
OFF_STATLIST = 0x5C           # unit+0x5c -> statlist (the w33 read of
                              # the getter 0x6256e0)
SL_FLAGS = 0x10               # statlist+0x10; 0x80000000 = EXTENDED
SL_FULL = 0x48                # extended: array ptr (+4 = u16 count)
SL_BASE = 0x24                # base:      array ptr (+4 = u16 count)
KEY_HP = 0x00060000           # layer0/stat6 packed key (health)
KEY_MAXHP = 0x00070000        # layer0/stat7 packed key (max health)
HP_SHIFT = 8                  # raw 14080 = 55 hp (w33: player shift-8)
MAX_REVIVES = 2               # the death-detector budget, then bank

# v15/v16: THE SERVER UNIT — where the hero's authoritative copy lives.
# The RUN72 first probe is a recorded NEGATIVE: the static twin table
# 0x79d2f8 (FUN_0045f1f0, the same bucket formula as the client's
# 0x79def8) does NOT hold the hero — the live walk answered EMPTY for
# (type 0, id 1) at attach ("SERVER unit NOT found", run72 gamectl.log
# 14:57:46Z), and the boost skipped. The Ghidra session then found the
# REAL server lookup: FUN_00550fc0(pGame, type, id) — the D2Game unit
# hash is PER-GAME, inside the Game struct: bucket = pGame +
# hashOffset[type] + (id & 0x7f)*4, records +0x00 type, +0x0c unit id,
# +0xe4 next (the SAME UnitAny shape), hashOffset table at 0x6e23d8 =
# {0:0x1120 player, 1:0x1320 monster, 2:0x1520 object, 3:0x1920 item,
# 4:0x1720 tile}. And FUN_00551060 names the client->server link: the
# CLIENT unit carries pGame at unit+0xA0 (gated by bit17 of unit+0xc8).
# 234 callers of FUN_00550fc0 = the simulation's unit core.
SERVER_HASH_BASE = 0x79D2F8   # NEGATIVE result — see above; kept so the
                              # run72 probe shape stays reproducible
GAME_LINK_OFF = 0xA0          # NEGATIVE on the client hero unit (run73:
                              # unit+0xa0=0, unit+0xc8=0x80000002 — bit17
                              # clear; the FUN_00551060 struct is some
                              # OTHER client-side struct, not the unit)
GAME_LINK_FLAG = 0x20000      # unit+0xc8 bit17 "has game link"
GAME_HASH_TYPE0 = 0x1120      # per-game server hash, type-0 block
                              # (FUN_00550fc0; offsets tbl 0x6e23d8)
PGAME_GLOBAL = 0x884B04       # NEGATIVE (run74: reads 0 while in-game —
                              # an optional/TCP-host context, not the
                              # single-player game)
GAME_SLOT_TABLE = 0x87AD78    # v21: the game-loop handle table (1024
                              # dword slots, bound CMP EBX,0x87bd78):
                              # nonzero values are the games' HANDLES
GAME_REGISTRY = 0x87BD78      # the registry OBJECT pointer: its hash
                              # table at registry+0x1c / mask at +0x24
                              # holds the Game structs, keyed BY HANDLE
                              # (FUN_0052c090 with ECX=registry — the
                              # byte-exact PUSH EBX / MOV ECX,ESI call)
# v21 runtime recipe (FUN_0052d660 -> FUN_0052c290 -> FUN_0052c090,
# disassembly-verified): reg = *(0x87bd78); tbl = *(reg+0x1c); mask =
# *(reg+0x24); for each nonzero slot handle h: bucket = h & mask;
# entry 12 bytes {next-offset, -, head}; node keyed h at node+0 IS
# the Game struct (critsec at node+0x18; GAME_Process(this=node)).

# v14: THE LIFE BOOST — the written pool (1000 hp shift-8) and the
# leg-start gate fraction (below 60% of max, engage before marching).
LIFE_RAW = 1000 << HP_SHIFT   # 0x0003e800
LEG_HP_GATE_NUM = 3           # hp*5 < max*3  <=>  hp < 60%
LEG_HP_GATE_DEN = 5

# the corridor-mouth CHOKE ZONE, widened in v13 to the whole corridor +
# seam band: a zero-gain leg ending HERE with live monsters adjacent
# gets the choke fight/dash (the mouth pack (5663-5683, 4713-4743) AND
# the roaming corridor packs — run68's hero traded hits down to death
# at (5681,470x) and (5694,4973)).
CHOKE_ZONE = (5590, 4680, 5740, 5070)

# v11: the TAB-pair automap anchors are DISABLED. This recomp's TAB is
# not automap-safe — the anchor pairs opened the INVENTORY panel
# instead (the run56-60 "TAB anomaly"), run65's frames show it open
# through the whole stall with every walk aim landing under it (sx
# 64-288) or in the HUD belt (sy 556+). The census + position reads
# are the sensors; anchors never fed a decision (the run51 lesson).
ANCHORS = False

# the exploration ladder (absolute subtiles). v12: run61's PROVEN
# corridor — the only route that ever reached the seam face alive
# (every leg ARRIVED); the corridor S-entry needs x 5677-5683 exact =
# c01's aim; v9-v11's deep-latitude a-legs dipped S into the mouth pack
# at (5663,4743) and run66 DIED there.
LADDER = [
    (5540, 4730),   # a01 camp SE quarter (run56/61/63 proven)
    (5640, 4728),   # a02 the far-E band exit (run61/63/66 proven)
    (5680, 4709),   # c01 the corridor S-entry (run61 ARRIVED 5679,4708)
    (5680, 4787),   # c02 S (run61 ARRIVED)
    (5680, 4865),   # c03 S (run61 ARRIVED)
    (5680, 4943),   # c04 S (run61 ARRIVED)
    (5680, 5013),   # c05 the corridor tail (run61 ARRIVED)
    (5654, 5054),   # c06 the face approach (run61 ARRIVED 5654,5053)
    # v14: THE SURGICAL RESUME (run69's named v14) — two aims, nothing
    # else; the old f-legs (5705..5790 small E steps) walked the hero
    # INTO the class-37 face pack at 15-18 hp and died 3/3.
    (5714, 5052),   # g01 the stone's x ON the fence latitude (run69's
                    # last alive pose was (5683,5052); 31 subtiles E)
    (5714, 5149),   # g02 THE COLD PLAINS WAYPOINT STONE (class 119),
                    # 97 subtiles due S of g01
    # the W-face fallback
    (5660, 5055),   # w01 face W
    (5640, 5054),   # w02 face W
    (5620, 5056),   # w03 face W
    (5605, 5062),   # w04 the SW corner probe
    (5608, 5095),   # w05 S past the seam at the far W
    (5714, 5149),   # w06 the stone
]

# v14 --resume: the two aims (the RUN69 v14 note verbatim). The stone
# (5714,5149) sits 97 subtiles due S of the proven fence latitude
# y≈5052; aim 1 is the stone's x ON that latitude.
RESUME_FENCE = (5714, 5052)
RESUME_STONE = (5714, 5149)


class FifoDead(Exception):
    """A None reply after a guest-alive retry: the stream is closed or
    the guest is gone. Nothing further can be sent."""


def u32(b, off=0):
    return int.from_bytes(b[off:off + 4], "little")


def s32(v):
    return v - (1 << 32) if v >= (1 << 31) else v


def wait_manifest(run_dir, log, timeout=180.0):
    """THE RUN28 FIX. gamectl/wp_claim loaded manifest.json once and
    refused when the guest pid was missing or dead; launched
    concurrently with the boot, the manifest may not exist yet (crash)
    or lack pid (KeyError) and the window was missed. Poll instead:
    return the manifest as soon as it carries a LIVE pid."""
    path = os.path.join(run_dir, "manifest.json")
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            man = json.load(open(path))
            pid = man.get("pid")
            if pid and guest_alive(pid):
                return man
        except (OSError, ValueError):
            pass
        time.sleep(1.0)
    return None


def competing_drivers(mypid):
    """Single-writer audit: any other lane driver alive. Own process
    group excluded (the wrapper self-match lesson)."""
    mygrp = os.getpgrp()
    out = subprocess.run(["ps", "-eo", "pid,pgid,args"], capture_output=True,
                         text=True).stdout
    hits = []
    for ln in out.splitlines():
        if "grep" in ln:
            continue
        for tag in ("wp_coldplains.py", "wp_claim.py", "wp_hunt.py",
                    "wp_click.py", "steer18.py", "steer19.py",
                    "steer20.py", "tail20.py", "gamectl.py"):
            if tag in ln:
                fields = ln.strip().split()
                pid, pgid = fields[0], fields[1]
                if pid != str(mypid) and pgid != str(mygrp):
                    hits.append(ln.strip())
                break
    return hits


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("run_dir")
    ap.add_argument("--deadline", type=float, default=1450.0,
                    help="seconds after attach when the exploration "
                         "ladder yields to the banking tail")
    ap.add_argument("--claim-latest", type=float, default=1750.0,
                    help="seconds after attach after which a discovery "
                         "is logged but not claimed (tail budget guard)")
    ap.add_argument("--no-tail", action="store_true")
    ap.add_argument("--resume", action="store_true",
                    help="v14 THE SURGICAL RESUME (the RUN69 v14 "
                         "note): skip the camp walk and the ladder; "
                         "two aims only — walk_to(5714,5052) then "
                         "walk_to(5714,5149) — then the proven "
                         "interact chain + the banking tail")
    ap.add_argument("--corridor-approach", action="store_true",
                    help="v22: prefix the resume legs with the "
                         "run61/69-proven corridor (a01..c06). "
                         "RUN78's evidence: with the server pool "
                         "adopted (59395/59395, hero unkillable) the "
                         "direct-aim fence leg STILL pinned at "
                         "(5557,4783) — the documented inner-fence "
                         "band — for the whole budget; the corridor "
                         "legs ARRIVED 3/3 in run61/69 and land the "
                         "hero at the face approach (5654,5054) "
                         "before the two aims")
    ap.add_argument("--resume-tries", type=int, default=60,
                    help="walk_to tries per resume leg (the town->"
                         "fence leg is ~430 subtiles at the walker's "
                         "21/33 step clamp — ~19 perfect steps, more "
                         "with fights and stalls)")
    ap.add_argument("--life-boost", action="store_true",
                    help="v15/v16 THE SERVER-SIDE LIFE BOOST: locate "
                         "the SERVER unit via pGame (unit+0xa0) and "
                         "the per-game D2Game unit hash (pGame+0x1120 "
                         "type-0 block), write the 1000-hp pool into "
                         "ITS statlist (the client chain is mirrored "
                         "for the orb) at attach and after every "
                         "revive. DEFAULT OFF — the natural-pool "
                         "evidence runs omit it")
    args = ap.parse_args()

    run_dir = os.path.abspath(args.run_dir)
    shots_dir = os.path.join(run_dir, "shots")
    log_path = os.path.join(run_dir, "gamectl.log")

    def log(msg):
        with open(log_path, "a") as f:
            f.write(f"{now()} {msg}\n")
        print(msg, flush=True)

    def latest_shot(tag):
        best = None
        try:
            names = sorted(os.listdir(shots_dir))
        except OSError:
            return None
        for name in names:
            if name.endswith(f"-{tag}.ppm"):
                best = os.path.join(shots_dir, name)   # sorted == seq order
        return best

    def ppm_mean(path, box):
        """Mean brightness of a P6 PPM inside box; log-only panel
        evidence (decisions never depend on it — the run51 lesson)."""
        try:
            with open(path, "rb") as f:
                data = f.read()
            if not data.startswith(b"P6"):
                return None
            i = data.index(b"255\n") + 4
            w, h = 800, 600
            x0, y0, x1, y1 = box
            x0, y0 = max(0, x0), max(0, y0)
            x1, y1 = min(w, x1), min(h, y1)
            if x1 <= x0 or y1 <= y0:
                return None
            row = w * 3
            acc = n = 0
            for y in range(y0, y1):
                base = i + y * row + x0 * 3
                seg = data[base:base + (x1 - x0) * 3]
                if len(seg) < (x1 - x0) * 3:
                    return None
                acc += sum(seg)
                n += len(seg)
            return acc / n if n else None
        except (OSError, ValueError):
            return None

    manifest = wait_manifest(run_dir, log)
    if manifest is None:
        log("REFUSE: no live manifest pid within 180 s (boot failed?)")
        return 3
    MANIFEST_PID[0] = manifest["pid"]

    comp = competing_drivers(os.getpid())
    if comp:
        log("REFUSE: competing drivers alive: " + "; ".join(comp))
        return 3
    if not guest_alive(MANIFEST_PID[0]):
        log(f"REFUSE: guest pid {MANIFEST_PID[0]} not alive")
        return 3

    drv = Driver(run_dir, log)
    if not drv.open():
        log("REFUSE: control fifo has no reader (guest dead?)")
        return 3
    log(f"attached: run={run_dir} pid={MANIFEST_PID[0]} "
        f"(single-writer audited; the run28 manifest-wait attach)")
    t0 = time.time()

    def step(line, pats, timeout=90.0):
        rep = drv.step(line, pats, timeout)
        if rep is None and guest_alive(MANIFEST_PID[0]):
            # one retry: a level load can stall presents past the reply
            # timeout with the guest perfectly alive
            log(f"RETRY (transient no-reply, guest alive): {line!r}")
            rep = drv.step(line, pats, timeout)
        if rep is None:
            log(f"FATAL: fifo reply None — the stream is closed or the "
                f"guest is gone; aborting (line: {line!r})")
            raise FifoDead(line)
        return rep

    def wait_presents(n):
        step(f"wait presents {n}", ["INPUT"])

    def read_mem(addr, ln):
        rep = step(f"read 0x{addr:08x} {ln}", ["MEM ", "MEM-ERR"])
        if "hex=" in rep:
            try:
                return bytes.fromhex(rep.split("hex=")[1].split()[0])
            except (ValueError, IndexError):
                return None
        return None

    def callf(addr, *a):
        argv = " ".join(f"0x{v:08x}" for v in a)
        rep = step(f"callf 0x{addr:x}" + (f" {argv}" if a else ""),
                   ["CALLGUESTF", "BLOCKER"])
        if "BLOCKER" in rep:
            raise FifoDead(f"guest callee trapped: {rep}")
        if "eax=" not in rep:
            return None
        return int(rep.split("eax=")[1].split()[0], 16)

    def hero_pos(tag):
        punit = callf(GET_PLAYER_UNIT)
        if not punit:
            log(f"[{tag}] hero read FAILED (pUnit 0)")
            return None, None
        x = callf(GET_UNIT_X, punit)
        y = callf(GET_UNIT_Y, punit)
        if x is None or y is None:
            return punit, None
        return punit, (s32(x), s32(y))

    def viewport():
        raw = read_mem(VIEWPORT_Y, 8)
        if not raw or len(raw) < 8:
            return (0, 0)
        return (s32(u32(raw, 4)), s32(u32(raw)))   # (vx, vy)

    def project(wx, wy):
        vx, vy = viewport()
        return ((wx - wy) * 16 - vx, (wx + wy) * 8 - vy)

    def hover_at(px, py):
        if not (0 <= px < 800 and 0 <= py < 600):
            return (0, 0, 0)
        step(f"move {px} {py}", ["INPUT"])
        wait_presents(6)
        raw = read_mem(HOVER_STATE, 0x24)
        if not raw or len(raw) < 0x20:
            return (0, 0, 0)
        return (u32(raw, 0x1C), u32(raw, 0x14), u32(raw))

    def anchor(name):
        step(f"shot {name}-notab", ["INPUT-SHOT"])
        step("key TAB", ["INPUT"])
        wait_presents(16)
        step(f"shot {name}", ["INPUT-SHOT"])
        step("key TAB", ["INPUT"])
        wait_presents(8)

    def census(note):
        """The client unit hash type-2 walk (wp_claim's proven reader).
        Returns (objects, waypoints): objects = [(rec, classid, uid)];
        waypoints = the class-set members with positions."""
        heads = HASH_BASE + 2 * 0x80 * 4
        objects = []
        for off in range(0, 128 * 4, 44):
            raw = read_mem(heads + off, 44)
            if not raw:
                continue
            for k in range(0, len(raw) - 3, 4):
                rec = u32(raw, k)
                hops = 0
                while rec and hops < 64:
                    hops += 1
                    r = read_mem(rec, 16)
                    if not r:
                        break
                    t, cl = u32(r), u32(r, 4)
                    uid = u32(r, 0xC)
                    if t != 2:
                        break
                    objects.append((rec, cl, uid))
                    nx = read_mem(rec + 0xE4, 4)
                    rec = u32(nx) if nx else 0
            if len(objects) > 400:
                break
        wps = []
        for rec, cl, uid in objects:
            if cl in WP_CLASSIDS:
                ox = callf(GET_UNIT_X, rec)
                oy = callf(GET_UNIT_Y, rec)
                wps.append((rec, cl, uid, s32(ox or 0), s32(oy or 0)))
        classes = sorted(set(o[1] for o in objects))
        log(f"[census {note}] {len(objects)} live object unit(s); "
            f"classes {classes}; waypoints {wps}")
        return objects, wps

    # ---- v12: the death detector + the choke fight (the RUN66 RECIPE)

    def read_stat_raw(punit, key):
        """One stat record's raw value, or None when absent. The client
        getter's own selection shape (w33-combat-observation's read of
        0x6256e0/0x6251d0): unit+0x5c statlist; flags+0x10 bit
        0x80000000 selects the FULL array (+0x48) else the BASE array
        (+0x24); the other array is scanned as the fallback before
        answering absent. Records are 8 bytes {u32 packed key,
        i32 value}, a 16-bit count at ptr+4; keys sort ascending, so
        the layer-0 stat-6/7 health pair sits in the first entries."""
        raw = read_mem(punit + OFF_STATLIST, 4)
        if not raw:
            return None
        sl = u32(raw)
        if not (0x10000 < sl < 0x7F000000):
            return None
        fl = read_mem(sl + SL_FLAGS, 4)
        if not fl:
            return None
        primary, secondary = ((SL_FULL, SL_BASE) if u32(fl) & 0x80000000
                              else (SL_BASE, SL_FULL))
        for arr_off in (primary, secondary):
            hd = read_mem(sl + arr_off, 8)
            if not hd or len(hd) < 8:
                continue
            arr = u32(hd)
            cnt = int.from_bytes(hd[4:6], "little")
            if not (0x10000 < arr < 0x7F000000) or cnt == 0 or cnt > 200:
                continue
            # two ALIGNED 40-byte chunks = the first 10 records (40 = 5
            # whole 8-byte records; 44 would straddle a record at the
            # chunk boundary — run67's maxhp key split across the seam
            # and read None). The health pair sorts in the first 10
            # (str..vit, pts, hp, maxhp).
            for chunk in (0, 1):
                recs = read_mem(arr + chunk * 40, 40)
                if not recs:
                    continue
                for k in range(0, len(recs) - 7, 8):
                    if u32(recs, k) == key:
                        return s32(u32(recs, k + 4))
        return None

    srv_cache = [None]

    def get_srv_unit(tag):
        """v23a: the SERVER unit's record address, cached per game
        load (find_server_unit's v21 chain is ~15 memory walks; the
        cache resets at every revive — a fresh game load = a fresh
        unit table and a fresh record). The cached value is the raw
        record pointer; the statlist reads re-validate it implicitly
        every time and a stale pointer degrades to the honest None."""
        if srv_cache[0] is None:
            srv_cache[0] = find_server_unit(tag)
        return srv_cache[0]

    def server_hp(tag):
        """v23a THE SERVER-HP TRUTH: (hp_raw, max_raw) from the SERVER
        unit's statlist pair, or None when the server record never
        answers. This is the authoritative pool death is computed
        against (the run78 adoption proof); the client mirror only
        follows and its post-boost read is a structural snapshot."""
        srv = get_srv_unit(tag)
        if srv is None:
            return None
        shp = read_stat_raw(srv, KEY_HP)
        smx = read_stat_raw(srv, KEY_MAXHP)
        if not shp and not smx:
            return None
        return (shp, smx)

    def hero_hp(tag):
        """(hp_raw, max_raw) — the death detector's read. The setter
        REMOVES zero-valued health records (the w33 'getter-defined
        zero'), so hp None/<=0 with maxhp present = DEAD; both absent
        = an inconclusive read (no statlist answered), never claimed
        as death. run56/66: the position accessors keep answering a
        corpse, so this read is the ONLY honest death witness mid-run.
        v23a THE SERVER-HP TRUTH: under --life-boost the SERVER unit's
        statlist pair answers FIRST — the run78/79 client mirror froze
        at the load-time recompute snapshot (a constant 26627/59395
        hp read: a structural delta, not damage) and that stale mirror
        tripped the walk_to LOW-HP dash and the leg-start HP gates on
        EVERY leg. Natural-pool runs (no boost) keep the client chain
        (the run66-70 death detector semantics, unchanged)."""
        if args.life_boost:
            srv = server_hp(tag)
            if srv is not None:
                return srv
            # the server chain answered empty (fresh boot before the
            # boost / a stale cache): fall back to the client chain
        raw = read_mem(PPLAYER_GLOBAL, 4)
        pplayer = u32(raw) if raw else 0
        if not pplayer:
            return (0, 0)
        hp = read_stat_raw(pplayer, KEY_HP)
        mx = read_stat_raw(pplayer, KEY_MAXHP)
        return (hp, mx)

    def hero_alive(tag):
        """True when the HP read says alive; False ONLY on the
        getter-defined zero (maxhp present, hp absent/<=0). An
        inconclusive read (both absent) logs and answers alive —
        banking on a broken read would waste the run."""
        hp, mx = hero_hp(tag)
        if hp and hp > 0:
            return True
        if not mx:
            log(f"[{tag}] hp read INCONCLUSIVE (hp {hp}, max {mx}) — "
                "no statlist answered; treating as alive")
            return True
        return False

    def find_stat_record(pplayer, arr_off, key):
        """The exact ADDRESS of the 8-byte {key,value} record for
        `key` inside the statlist array at pplayer+0x5c -> +arr_off
        (SL_FULL / SL_BASE), or None. The same scan shape the death
        detector reads (records sort ascending; the health pair sits
        in the first 10 = two aligned 40-byte chunks)."""
        sraw = read_mem(pplayer + OFF_STATLIST, 4)
        if not sraw:
            return None
        sl = u32(sraw)
        if not (0x10000 < sl < 0x7F000000):
            return None
        hd = read_mem(sl + arr_off, 8)
        if not hd or len(hd) < 8:
            return None
        arr = u32(hd)
        cnt = int.from_bytes(hd[4:6], "little")
        if not (0x10000 < arr < 0x7F000000) or cnt == 0 or cnt > 200:
            return None
        for chunk in (0, 1):
            recs = read_mem(arr + chunk * 40, 40)
            if not recs:
                continue
            for k in range(0, len(recs) - 7, 8):
                if u32(recs, k) == key:
                    return arr + chunk * 40 + k + 4   # the value dword
        return None

    def find_pgame(tag):
        """v21: the single-player Game struct — the byte-exact
        FUN_0052c290: `MOV EBX,ECX` (the slot handle), `LEA EAX,[ESI+0x44]`
        / `PUSH EAX` / `PUSH EBX` / `MOV ECX,ESI` (ESI = DAT_0087bd78)
        -> FUN_0052c090(this = THE REGISTRY OBJECT, arg0 = handle):
        hash table at registry+0x1c, mask at registry+0x24, bucket =
        handle & mask, 12-byte entries {next-offset, -, head}, nodes
        keyed by the HANDLE at node+0, and the resolved node IS the
        Game struct (the loop asserts critsec at node+0x18, then
        GAME_Process(this=node)). The run77 probe's slot object
        (+0x1c = 0) is the recorded negative that pins the hash to
        the REGISTRY, not the slot objects."""
        rraw = read_mem(GAME_REGISTRY, 4)
        reg = u32(rraw) if rraw else 0
        if not (0x10000 < reg < 0x7F000000):
            log(f"[{tag}] pGame: registry 0x87bd78 -> 0x{reg:08x} "
                "implausible")
            return []
        traw = read_mem(reg + 0x1C, 4)
        tbl = u32(traw) if traw else 0
        mraw = read_mem(reg + 0x24, 4)
        mask = u32(mraw) if mraw else 0
        log(f"[{tag}] pGame: registry obj 0x{reg:08x} tbl 0x{tbl:08x} "
            f"mask 0x{mask:x}")
        if not (0x10000 < tbl < 0x7F000000) or mask == 0 \
                or mask > 0xFFFF:
            return []
        handles = []
        for off in range(0, 4096, 44):
            ln = min(44, 4096 - off)
            raw = read_mem(GAME_SLOT_TABLE + off, ln)
            if not raw:
                continue
            for k in range(0, len(raw) - 3, 4):
                v = u32(raw, k)
                if v and v != 0xFFFFFFFF:
                    handles.append((off // 4 + k // 4, v))
        log(f"[{tag}] pGame: {len(handles)} nonzero handle slot(s): "
            + " ".join(f"[{i}]=0x{v:08x}" for i, v in handles[:8]))
        cands = []
        for sidx, h in handles:
            idx = h & mask
            ent = read_mem(tbl + idx * 12, 12)
            if not ent or len(ent) < 12:
                log(f"[{tag}] pGame: handle 0x{h:08x} bucket {idx} "
                    "unreadable")
                continue
            nxt_off = u32(ent)
            node = u32(ent, 8)
            if node >= 0x80000000:
                node = 0
            hops = 0
            while node and hops < 16:
                hops += 1
                kv = read_mem(node, 4)
                if kv and u32(kv) == h:
                    craw = read_mem(node + 0x18, 4)
                    crit = u32(craw) if craw else 0
                    ok = 0x10000 < crit < 0x7F000000
                    log(f"[{tag}] pGame: HANDLE MATCH slot {sidx} "
                        f"0x{h:08x} -> node 0x{node:08x} ({hops} hop, "
                        f"critsec 0x{crit:08x} "
                        f"{'ok' if ok else 'BAD'})")
                    if ok and node not in cands:
                        cands.append(node)
                    break
                nraw = read_mem(node + nxt_off + 4, 4)
                node = u32(nraw) if nraw else 0
                if node >= 0x80000000:
                    node = 0
            else:
                log(f"[{tag}] pGame: handle 0x{h:08x} bucket {idx}: "
                    f"no key match in {hops} node(s)")
        if not cands:
            log(f"[{tag}] pGame: no node matched any handle")
        return cands

    def find_server_unit(tag):
        """v17/v18: the hero's SERVER unit — the per-game D2Game
        hash, pGame resolved live (find_pgame). Then FUN_00550fc0's
        exact bucket walk: type-0 block at pGame + 0x1120 +
        (id & 0x7f)*4, records +0x00 type / +0x0c id / +0xe4 next,
        matching the hero's own (type, id). The run72/73/74 probes
        are the recorded negatives that eliminated the twin table
        (0x79d2f8: empty), the client-unit link (unit+0xa0: 0), and
        the optional-server global (0x884b04: 0 in-game). Returns
        the record address or None (logged, never guessed)."""
        raw = read_mem(PPLAYER_GLOBAL, 4)
        pplayer = u32(raw) if raw else 0
        if not pplayer:
            return None
        r = read_mem(pplayer, 16)
        if not r or len(r) < 16:
            return None
        utype, uid = u32(r), u32(r, 0xC)
        for pgame in find_pgame(tag):
            bucket_addr = pgame + GAME_HASH_TYPE0 + (uid & 0x7f) * 4
            b = read_mem(bucket_addr, 4)
            rec = u32(b) if b else 0
            log(f"[{tag}] server hash bucket @0x{bucket_addr:08x} -> "
                f"first 0x{rec:08x} (pGame candidate 0x{pgame:08x})")
            hops = 0
            while rec and hops < 64:
                hops += 1
                rr = read_mem(rec, 16)
                if not rr:
                    break
                rtype, rid = u32(rr), u32(rr, 0xC)
                if rtype == utype and rid == uid:
                    log(f"[{tag}] SERVER unit: rec 0x{rec:08x} (type "
                        f"{rtype} id {rid}, {hops} hop(s); client "
                        f"0x{pplayer:08x}; pGame 0x{pgame:08x})")
                    return rec
                nx = read_mem(rec + 0xE4, 4)
                rec = u32(nx) if nx else 0
            log(f"[{tag}] SERVER unit NOT in candidate 0x{pgame:08x}'s "
                f"type-0 hash (walked {hops} record(s))")
        log(f"[{tag}] SERVER unit NOT found in any pGame candidate "
            f"(type {utype} id {uid})")
        return None

    def life_boost(tag):
        """v15/v16 THE SERVER-SIDE LIFE BOOST (the RUN70 verdict: the
        client-unit writes are cosmetic — the client hp record is
        SERVER-synced while death is computed SERVER-side). Locates
        the SERVER unit (find_server_unit: pGame off unit+0xA0, the
        per-game D2Game hash) and
        writes the 1000-hp pool into ITS hp AND maxhp records in
        BOTH statlist arrays (FULL +0x48 and BASE +0x24) — the same
        8-byte keyed-record shape the driver already reads, on the
        unit the syncs come FROM — then mirrors the write into the
        client chain so the orb matches immediately. Verification
        reads back through the OTHER chain: the server record read
        AND the client hp read 30 presents later — if the client
        pool follows without a fresh client write, the server
        adopted the boost. Honest record: every write is logged
        with its exact address and old->new raw."""
        raw = read_mem(PPLAYER_GLOBAL, 4)
        pplayer = u32(raw) if raw else 0
        if not pplayer:
            log(f"[{tag}] LIFE-BOOST skipped: no player unit")
            return False
        srv = get_srv_unit(tag)
        if srv is None:
            log(f"[{tag}] LIFE-BOOST v15 SKIPPED: no server unit — "
                "the authoritative statlist is unreachable; the "
                "client-chain write alone is proven cosmetic")
            return False
        wrote = []
        for unit, uname in ((srv, "SERVER"), (pplayer, "client")):
            for arr_off, aname in ((SL_FULL, "FULL"), (SL_BASE, "BASE")):
                for key, kname in ((KEY_HP, "hp"), (KEY_MAXHP, "maxhp")):
                    addr = find_stat_record(unit, arr_off, key)
                    if addr is None:
                        continue
                    old = read_mem(addr, 4)
                    oldv = s32(u32(old)) if old else None
                    step(f"write 0x{addr:08x} {LIFE_RAW:08x}",
                         ["MEMW", "MEM-ERR"])
                    wrote.append((kname, f"{uname}/{aname}", addr, oldv))
                    log(f"[{tag}] LIFE-BOOST write {kname} "
                        f"({uname} {aname} array) @0x{addr:08x}: "
                        f"raw {oldv} -> {LIFE_RAW} "
                        f"(= {LIFE_RAW >> HP_SHIFT} hp)")
        if not wrote:
            log(f"[{tag}] LIFE-BOOST found NO hp/maxhp records to "
                "write in EITHER unit (statlist shape changed?)")
            return False
        wait_presents(30)
        shp = read_stat_raw(srv, KEY_HP)
        smx = read_stat_raw(srv, KEY_MAXHP)
        hp, mx = hero_hp(tag)
        adopted = bool(hp and hp >= LIFE_RAW)
        log(f"[{tag}] LIFE-BOOST read-back after 30 presents: "
            f"SERVER hp {shp}/{smx} raw "
            f"({(shp or 0) >> HP_SHIFT}/{(smx or 1) >> HP_SHIFT} hp); "
            f"client mirror hp {hp}/{mx} raw "
            f"({(hp or 0) >> HP_SHIFT}/{(mx or 1) >> HP_SHIFT} hp) — "
            + ("SERVER ADOPTED (client follows the server pool)"
               if adopted else
               "client did NOT follow — the write did not reach the "
               "authoritative pool or the sync refuses it")
            + f"; writes {[(w[0], w[1]) for w in wrote]}")
        # v23a: the post-boost orb shot (the run-record PNG keeper —
        # the orb must show the boosted pool the moment the client
        # mirror adopts it)
        step(f"shot {tag}-orb", ["INPUT-SHOT"])
        return True

    revives = [0]

    def revive(tag):
        """THE DEATH DETECTOR's action (the recipe item 3). The proven
        tail ESC + SAVE AND EXIT lands on the title screen (it saved
        through run56's death); the boot menu chain then reloads the
        hero ALIVE IN TOWN in seconds. Returns True on a live hero."""
        step(f"shot {tag}-death", ["INPUT-SHOT"])
        step("key ESCAPE", ["INPUT"])
        wait_presents(8)
        step("click 355 255", ["INPUT"])
        wait_presents(90)
        # the boot prefix's menu chain verbatim (input-run56.txt 18-32)
        step("click 400 307", ["INPUT"])   # single player
        wait_presents(200)
        step("click 170 130", ["INPUT"])   # FleetHero
        wait_presents(30)
        step("click 690 555", ["INPUT"])   # OK
        wait_presents(60)
        for i in range(50):
            wait_presents(60)
            raw = read_mem(PPLAYER_GLOBAL, 4)
            p = u32(raw) if raw else 0
            if p:
                hp, mx = hero_hp("revive")
                if hp and hp > 0:
                    _, pos = hero_pos("revive")
                    log(f"[{tag}] REVIVED at {pos} (hp {hp}/{mx} raw) "
                        f"after {i + 1} world polls")
                    # AlwaysRun resets per game load — re-arm the dash
                    step(f"write 0x{ALWAYSRUN:08x} 01000000",
                         ["MEMW", "MEM-ERR"])
                    # v14: a fresh game load also respawns fresh
                    # (55-hp) stats — re-apply the life boost before
                    # the hero walks anywhere (only under --life-boost)
                    if args.life_boost:
                        srv_cache[0] = None  # fresh game = fresh unit table
                        life_boost(tag)
                    return True
        log(f"[{tag}] revive FAILED — the hero never came back alive")
        return False

    def alive_or_revive(tag):
        """THE DEATH DETECTOR with action. True when the hero is alive
        (a caught death is revived, bounded MAX_REVIVES; past that the
        caller banks). False answers only the getter-defined zero."""
        if hero_alive(tag):
            return True
        hp, mx = hero_hp(tag)
        log(f"[{tag}] DEATH: hp raw {hp} (max {mx}) — the accessors "
            "answered a corpse")
        if revives[0] >= MAX_REVIVES:
            log("[revive] revive budget spent; banking")
            return False
        revives[0] += 1
        return revive(tag)

    def resume_leg_gate(tag):
        """v15: THE LEG-START HP GATE for the resume legs (the ladder
        legs have had it since v14). Below 60% hp at a leg start the
        adjacent pack is engaged (the bounded choke fight) BEFORE the
        march — the run69/70 heroes died marching INTO the face packs
        at low hp. False = the hero died in the gate fight past the
        revive budget; the caller banks."""
        hp_g, mx_g = hero_hp(tag)
        if mx_g and hp_g and hp_g * LEG_HP_GATE_DEN \
                < mx_g * LEG_HP_GATE_NUM:
            log(f"[{tag}] leg-start HP gate: "
                f"{(hp_g >> HP_SHIFT)}/{(mx_g >> HP_SHIFT)} hp "
                f"< {LEG_HP_GATE_NUM * 100 // LEG_HP_GATE_DEN}% — "
                "engaging before the march")
            if choke_protocol(tag) and not alive_or_revive(tag):
                return False
        return True

    def census_monsters(note, max_units=6):
        """The type-1 (monster) chains of the same client hash (the
        census's type-2 walk generalised; w33's lookup shape). Returns
        [(rec, classid, uid, x, y)] — bounded so the step budget
        survives a big pack."""
        heads = HASH_BASE + 1 * 0x80 * 4
        out = []
        for off in range(0, 128 * 4, 44):
            raw = read_mem(heads + off, 44)
            if not raw:
                continue
            for k in range(0, len(raw) - 3, 4):
                rec = u32(raw, k)
                hops = 0
                while rec and hops < 64:
                    hops += 1
                    r = read_mem(rec, 16)
                    if not r:
                        break
                    if u32(r) != 1:
                        break
                    cl, uid = u32(r, 4), u32(r, 0xC)
                    x = callf(GET_UNIT_X, rec)
                    y = callf(GET_UNIT_Y, rec)
                    out.append((rec, cl, uid, s32(x or 0), s32(y or 0)))
                    if len(out) >= max_units:
                        log(f"[monsters {note}] {out}")
                        return out
                    nx = read_mem(rec + 0xE4, 4)
                    rec = u32(nx) if nx else 0
        log(f"[monsters {note}] {out}")
        return out

    def choke_protocol(tag):
        """THE CHOKE FIGHT (the recipe item 2) for the class-37/83
        mouth pack. Phase A: bounded hover-verified ATTACK clicks on
        the two nearest monsters — clicks near monsters are attack
        orders (the run14b lesson; here that is the weapon), HP-
        guarded at 60% so the pack can never chew through. Phase B:
        THE DASH — AlwaysRun re-armed, then the caller re-walks the
        leg target with the permissive hover (a monster under the
        cursor is ACCEPTED; the standing run order absorbs
        hit-recovery instead of fight-locking). Returns True when a
        pack was actually engaged."""
        _, pos = hero_pos(tag)
        if pos is None:
            return False
        mons = census_monsters(tag)
        near = [m for m in mons
                if (m[3] - pos[0]) ** 2 + (m[4] - pos[1]) ** 2 <= 45 ** 2]
        if not near:
            log(f"[{tag}] choke: pinned but no live monster within 45 "
               "subtiles — plain terrain, no fight")
            return False
        near.sort(key=lambda m: (m[3] - pos[0]) ** 2 + (m[4] - pos[1]) ** 2)
        volleys = 0
        for rec, cl, uid, mxp, myp in near[:2]:
            px, py = project(mxp, myp)
            px = max(24, min(776, px))
            py = max(24, min(518, py))
            hit = None
            flag, htype, hid = hover_at(px, py)
            if flag and htype == 1 and hid == uid:
                hit = (px, py)
            else:
                for dx, dy in ((-16, 0), (16, 0), (0, -16), (0, 10),
                               (-10, -10), (10, -10), (-24, 0), (24, 0)):
                    f2, t2, i2 = hover_at(px + dx, py + dy)
                    if f2 and t2 == 1 and i2 == uid:
                        hit = (px + dx, py + dy)
                        break
            if not hit:
                log(f"[{tag}] choke: monster uid {uid} class {cl} never "
                    "hovered; skipping to the next")
                continue
            log(f"[{tag}] choke phase A: attacking uid {uid} class {cl} "
                f"at pixel {hit}")
            for v in range(3):
                step(f"click {hit[0]} {hit[1]}", ["INPUT"])
                wait_presents(45)
                volleys += 1
            hp, mx = hero_hp(tag)
            hpv = (hp or 0) >> HP_SHIFT
            mxv = (mx or 1) >> HP_SHIFT
            log(f"[{tag}] choke: hp {hpv}/{mxv} after {volleys} volleys")
            if not hero_alive(tag):
                return True   # the caller's alive_or_revive handles it
            if mxv and hpv * 5 < mxv * 3:
                log(f"[{tag}] choke: HP guard tripped — straight to "
                    "the dash")
                break
        log(f"[{tag}] choke phase B: the dash (AlwaysRun re-armed, "
            "permissive hover, far-target chains)")
        step(f"write 0x{ALWAYSRUN:08x} 01000000", ["MEMW", "MEM-ERR"])
        return True

    # the refused-step jitter ladder (v4, the run58 lesson): from an
    # unchanged pose the walker re-computes the IDENTICAL step; if that
    # exact target cell pathfind-refuses, the loop dead-locks (run58
    # r04-r06: 18 identical refused steps at (5561,4759)). On a no-move
    # try, shift the next step target laterally.
    STEP_JITTERS = ((0, 0), (5, -5), (-5, 5), (0, -8), (8, 0), (-8, 2),
                    (4, 4), (-4, -6), (10, 10), (0, 12), (12, 0), (6, 14))

    # v8: the jitter cycle persists ACROSS legs (run62 pinned at the
    # corridor mouth for 3 legs: each leg restarted the cycle, so the
    # far-E offsets (10,10)/(12,0) — positions 9/12 — never fired
    # within a 6-try leg)
    jitter_i = 0

    def unproject(px, py):
        """The inverse of project(): a CLIENT PIXEL back to world
        subtiles. project: px=(wx-wy)*16-vx, py=(wx+wy)*8-vy
        => a=(px+vx)/16=wx-wy, b=(py+vy)/8=wx+wy
        => wx=(a+b)/2, wy=(b-a)/2."""
        vx, vy = viewport()
        a = (px + vx) / 16.0
        b = (py + vy) / 8.0
        return (round((a + b) / 2), round((b - a) / 2))

    def walk_to(wx, wy, tag, max_tries=6, permissive=False, wait_p=240):
        """The closed-loop walker with the run47 hover guard: a step
        whose click pixel would rest on a UNIT is re-aimed sideways so
        the click stays a WALK. v4/v5/v8: the refused-step jitter with
        a persistent cycle. v10 (THE RUN64 PIN ROOT CAUSE): the step
        target is clamped in CLIENT-PIXEL space — the world-delta clamp
        alone let the click pixel fall outside the 800x600 client.
        v11 (THE RUN65 PIN ROOT CAUSE, from the archived log + frames):
        v10 still clamped into DEAD UI — in the pinned legs EVERY aim
        landed either under the OPEN INVENTORY PANEL (sx 64-288; the
        TAB-pair anchors toggle it, this recomp's TAB is not automap-
        safe) or in the BOTTOM HUD BELT ROW (sy 556-700; v10's 568 y-
        bound is INSIDE the belt) or off-screen left — not one aim
        landed in live world pixels. Fixes: (a) anchors are disabled
        (ANCHORS=False below) so no panel can ever open; (b) ONE clamp
        AFTER jitter/recovery into the live world rectangle — v12: the
        y bound is 518, clear of the HUD BUTTON ROW (528-552) that
        v11's 540 sat on (the run66 inventory accident); (c) from the
        2nd consecutive zero-gain try, alternate short N/E RECOVERY
        steps — on-screen at any camera, they unpress obstacles and
        any successful step re-centers the camera (the drifted camera
        never re-centers while the hero stands still).
        v12 additions: (d) the DEATH DETECTOR polls HP on every
        zero-gain try (a caught death revives — bounded — instead of
        ghost-walking the budget); (e) PERMISSIVE mode for the CHOKE
        DASH: the hover guard is skipped entirely (a monster under the
        cursor is ACCEPTED — the click becomes the attack-chase that
        carries the hero THROUGH the pack while the far target keeps
        the run order alive) and the N/E recovery steps stay off (the
        aim never leaves the far target), with a faster re-issue
        cadence (wait_p=120-140) to absorb hit-recovery."""
        nonlocal jitter_i
        prev = None
        stall_n = 0
        for attempt in range(1, max_tries + 1):
            _, pos = hero_pos(tag)
            if pos is None:
                wait_presents(120)
                _, pos = hero_pos(tag)
                if pos is None:
                    return False
            err = (wx - pos[0], wy - pos[1])
            dist = (err[0] ** 2 + err[1] ** 2) ** 0.5
            if abs(err[0]) <= ARRIVE_TOL and abs(err[1]) <= ARRIVE_TOL:
                log(f"[{tag}] ARRIVED at {pos} (within {ARRIVE_TOL} "
                    f"subtiles) on try {attempt}")
                return True
            k = 1.0
            if abs(err[0] - err[1]) > 21:
                k = min(k, 21.0 / abs(err[0] - err[1]))
            if abs(err[0] + err[1]) > 33:
                k = min(k, 33.0 / abs(err[0] + err[1]))
            sx_t = round(pos[0] + err[0] * k)
            sy_t = round(pos[1] + err[1] * k)
            jx = jy = 0
            recovery = ""
            if prev is not None and abs(pos[0] - prev[0]) \
                    + abs(pos[1] - prev[1]) < 2:
                stall_n += 1
                # v12(d)/v13: a zero-gain try is where a fight-lock
                # death hides — read the HP pair once; it both feeds
                # the death detector and, when the hero is trading
                # hits (<50% hp), flips the rest of the leg into the
                # PERMISSIVE DASH (the recipe's answer: run THROUGH
                # the fight absorbing hit-recovery — never stand and
                # trade at level 1; run68 died trading at 16/55)
                hp_s, mx_s = hero_hp(tag)
                if mx_s and hp_s and hp_s * 2 < mx_s and not permissive:
                    permissive = True
                    wait_p = 140
                    log(f"[{tag}] LOW HP {(hp_s >> HP_SHIFT)}/"
                        f"{(mx_s >> HP_SHIFT)} — the rest of this leg "
                        "dashes permissive")
                if mx_s and not (hp_s and hp_s > 0):
                    if not alive_or_revive(tag):
                        return False
                jx, jy = STEP_JITTERS[jitter_i % len(STEP_JITTERS)]
                jitter_i += 1
                sx_t += jx
                sy_t += jy
                if stall_n >= 2 and not permissive:
                    # v11 recovery: see the docstring — a short N (even
                    # stalls) / E (odd) step unpresses the obstacle and
                    # re-centers the camera. (The dash keeps aiming the
                    # far target THROUGH the pack instead.)
                    if stall_n % 2 == 0:
                        sx_t, sy_t = pos[0], pos[1] - 5
                        recovery = f"(recovery N stall{stall_n})"
                    else:
                        sx_t, sy_t = pos[0] + 5, pos[1]
                        recovery = f"(recovery E stall{stall_n})"
            else:
                stall_n = 0
            prev = pos
            # v12: ONE clamp, AFTER jitter/recovery, into the LIVE WORLD
            # rectangle: y <= 518 clears the HUD BUTTON ROW (528-552 —
            # v11's 540 bound sat ON it and one click opened the
            # inventory mid-ladder, run66) as well as the belt (~548);
            # with the anchors disabled no panel can be open, so the
            # full width is live world.
            px, py = project(sx_t, sy_t)
            px = max(24, min(776, px))
            py = max(24, min(518, py))
            sx_t, sy_t = unproject(px, py)
            guard = ""
            if permissive:
                # v12(e): the CHOKE DASH — no hover probing at all;
                # the aim pixel is live world, deliver it as-is
                guard = "(permissive dash; hover skipped)"
            else:
                flag, htype, hid = hover_at(px, py)
                if flag:
                    for dx, dy in ((0, 24), (0, -24), (24, 0), (-24, 0)):
                        f2, _, _ = hover_at(px + dx, py + dy)
                        if not f2:
                            sx_t += round((dx / 16.0 + dy / 8.0) / 2)
                            sy_t += round((dy / 8.0 - dx / 16.0) / 2)
                            guard = f"(jitter {dx},{dy})"
                            break
                    else:
                        guard = "(unit-hovered; walking anyway)"
            rep = step(f"walkto {sx_t} {sy_t}",
                       ["WALKTO ", "WALKTO-ERR"])
            log(f"[{tag}] try {attempt}: hero {pos} err {err} "
                f"dist {dist:.0f} -> walkto {sx_t},{sy_t} "
                f"(j{jx},{jy}) {recovery}{guard}")
            wait_presents(wait_p)
        _, pos = hero_pos(tag)
        log(f"[{tag}] walk ended off-target at {pos}")
        return False

    def discover(wps):
        """A waypoint-class unit that is NOT the town's known one.
        v13: the town stone is excluded BY POSITION too — uids are
        per-game dynamic, and after a death-revive (a fresh game load)
        the town waypoint re-enters the census under a NEW uid (run68:
        uid 84 at the same (5499,4689)) — the uid-only filter claimed
        the TOWN stone and burned the run's tail."""
        _, pos = hero_pos("disc")
        cand = [w for w in wps
                if (w[2], w[3], w[4]) != TOWN_WP
                and abs(w[3] - TOWN_WP[1]) + abs(w[4] - TOWN_WP[2]) > 6]
        if not cand:
            return None
        if pos and len(cand) > 1:
            cand.sort(key=lambda w: (w[3] - pos[0]) ** 2 +
                                     (w[4] - pos[1]) ** 2)
        return cand[0]

    def queue_state(pplayer, note):
        rep = step(f"read 0x{pplayer + OFF_CLIENT:08x} 4", ["MEM "])
        client = u32(bytes.fromhex(rep.split("hex=")[1])) \
            if "hex=" in rep else 0
        qraw = read_mem(client + OFF_QUEUE, 16)
        q = [u32(qraw, i) for i in range(0, 16, 4)] if qraw else []
        log(f"[wp] queue[{note}]: {q}")
        return q

    def shot_panel(tag):
        step(f"shot {tag}", ["INPUT-SHOT"])
        p = latest_shot(tag)
        m = ppm_mean(p, (250, 120, 560, 430)) if p else None
        log(f"[wp] shot {tag} (panel-region brightness {m})")

    def claim(wnote, wp, pplayer):
        """The runs 48/50/54-proven interact ladder on the new unit.
        NO panel-entry clicks: a LIT entry in the waypoint panel is a
        TRAVEL order (it would teleport the hero mid-claim); activation
        is the stone interact itself (the panel lit Rogue Encampment in
        48/50/54 with no entry click)."""
        rec, cl, uid, ox, oy = wp
        log(f"[claim {wnote}] waypoint unit rec 0x{rec:08x} class {cl} "
            f"uid {uid} at ({ox},{oy})")
        draw = read_mem(rec + 0xC0, 16)
        if draw:
            log(f"[claim {wnote}] gates: +0xc4 bit1 operable="
                f"{bool(u32(draw, 4) & 2)} +0xc8 bit7 selectable="
                f"{bool(u32(draw, 8) & 0x80)}")
            if not u32(draw, 4) & 2:
                # v11 fresh-stone repair (WP_ACTIVATION_RCA): the
                # drainer FUN_0047d410 gates on +0xc4 bit1 OPERABLE; a
                # freshly loaded stone may spawn with it clear and the
                # drain would refuse silently. OR the bit in place.
                newflags = u32(draw, 4) | 0x2
                step(f"write 0x{rec + 0xC4:08x} {newflags:08x}",
                     ["MEMW", "MEM-ERR"])
                chk = read_mem(rec + 0xC0, 16)
                log(f"[claim {wnote}] operable repair write -> now "
                    f"{bool(u32(chk, 4) & 2) if chk else 'readback?'}")
        walk_to(ox, oy, f"{wnote}-park", max_tries=6)
        # reduced hover grid (evidence + the native click attempt; the
        # armer callf below is the claim and needs no pixels)
        hit = None
        ax, ay = project(ox, oy)
        for dy in (0, -16, -32, -48, -64):
            for dx in (0, -16, 16, -32, 32):
                px, py = ax + dx, ay + dy
                flag, htype, hid = hover_at(px, py)
                if flag and htype == 2 and hid == uid:
                    hit = (px, py)
                    break
                if flag and htype == 2:
                    log(f"[hover] ({px},{py}) other object type 2 "
                        f"id {hid}")
            if hit:
                break
        step(f"shot {wnote}-pre-click", ["INPUT-SHOT"])
        if hit:
            px, py = hit
            log(f"[claim {wnote}] hover-verified waypoint pixel "
                f"({px},{py}); clicking")
            step(f"click {px} {py}", ["INPUT"])
        else:
            log(f"[claim {wnote}] hover never reached the sprite; "
                "arming the queue directly")
        wait_presents(40)
        q = queue_state(pplayer, "after-click")
        shot_panel(f"{wnote}-panel-1")
        armed = bool(q) and q[0] == 1
        if not armed:
            log(f"[claim {wnote}] arming via FUN_0045bf40"
                f"(0x13,pPlayer,2,{uid})")
            callf(QUEUE_ARM, INTERACT_KIND, pplayer, 2, uid)
            q = queue_state(pplayer, "armed")
            armed = bool(q) and q[0] == 1
            if not armed:
                log(f"[claim {wnote}] the armer left the queue empty "
                    "(its type-0 guard refused?)")
        if armed:
            # the frame loop's walk-first retry: give it time
            for poll in range(1, 5):
                wait_presents(180)
                q = queue_state(pplayer, f"poll{poll}")
                armed = bool(q) and q[0] == 1
                if not armed:
                    break
        if armed:
            log(f"[claim {wnote}] still armed; explicit drain "
                "FUN_0047d470")
            callf(QUEUE_DRAIN, pplayer)
            wait_presents(120)
            q = queue_state(pplayer, "after-drain")
            shot_panel(f"{wnote}-panel-2")
            armed = bool(q) and q[0] == 1
        if armed:
            log(f"[claim {wnote}] re-arming + draining (second attempt)")
            callf(QUEUE_ARM, INTERACT_KIND, pplayer, 2, uid)
            queue_state(pplayer, "re-armed")
            callf(QUEUE_DRAIN, pplayer)
            wait_presents(120)
            q = queue_state(pplayer, "after-rearm-drain")
            shot_panel(f"{wnote}-panel-3")
            armed = bool(q) and q[0] == 1
        if armed:
            log(f"[claim {wnote}] queue STILL armed — the interact did "
                "not complete")
        elif q and q[0] == 0:
            log(f"[claim {wnote}] queue CONSUMED — the interact "
                "pipeline accepted it")
        step(f"log WP56-{wnote.upper()}-INTERACT-DONE", ["INPUT"])

    try:
        # v12: AlwaysRun ON (the recipe's dash enabler — the run66 mouth
        # choke fight-locked a walking hero to death). Inside the try so
        # every helper (step/read_mem) is defined; read-back logged.
        step(f"write 0x{ALWAYSRUN:08x} 01000000", ["MEMW", "MEM-ERR"])
        achk = read_mem(ALWAYSRUN, 4)
        log(f"[attach] AlwaysRun -> "
            f"{u32(achk) if achk and len(achk) >= 4 else 'READ-BACK?'}")
        # v12: the HP baseline (the death detector's live reference;
        # also the first exercise of the statlist read machinery)
        hp0, mx0 = hero_hp("attach")
        log(f"[attach] hero hp raw {hp0}/{mx0} "
            f"({(hp0 or 0) >> HP_SHIFT}/{(mx0 or 1) >> HP_SHIFT} hp)")
        # v14: THE LIFE BOOST — the concurrent life-boost route's
        # write; GATED behind --life-boost so the surgical resume
        # (--resume) runs at the hero's natural pool (an unconditional
        # boost would confound its outcome evidence). Their route:
        # --life-boost without --resume; every exact write is logged
        # into the run record either way.
        if args.life_boost:
            life_boost("attach")
        else:
            log("[attach] life boost NOT applied (--life-boost off; "
                "the hero's natural pool)")
        step("log WP56-ATTACH", ["INPUT"])
        if ANCHORS:
            anchor("g0-spawn")
        pplayer, spawn = hero_pos("spawn")
        if not pplayer or spawn is None:
            log("WP56-NO-PLAYER; banking")
            raise FifoDead("no player unit at attach")
        log(f"[spawn] pPlayer {pplayer:08x} at {spawn}")

        # ---- phase 1: the proven camp waypoint walk + the baseline ----
        _, wps0 = census("spawn")
        town_seen = [w for w in wps0 if (w[2], w[3], w[4]) == TOWN_WP]
        log(f"[phase1] town waypoint unit present: {bool(town_seen)}")
        if args.resume:
            # v14: the surgical resume runs EXACTLY the two aims; the
            # camp waypoint walk is phase-1 of the full ladder only.
            log("[resume] camp waypoint walk SKIPPED (the surgical "
                "resume's two aims only)")
        elif walk_to(*CAMP_WP, "campwp"):
            log("[phase1] camp waypoint walk REPRODUCED")
        if ANCHORS:
            anchor("campwp-map")
        census("campwp")

        # ---- v14: THE SURGICAL RESUME (--resume; the RUN69 v14 note
        # verbatim). Aim 1 (5714,5052): the stone's x on the proven
        # fence latitude — from the town spawn this single closed-loop
        # leg rides the game's own pathfinder down the proven corridor
        # (its steps re-aim every 21/33-clamped try) and then marches
        # E along the fence into the class-37/139 face span. Aim 2
        # (5714,5149): the drop S to the stone. Leg 2 is attempted
        # whenever the hero is alive — a leg-1 refusal at the wall
        # does not by itself preclude the S route, and the end poses +
        # censuses are the recorded evidence either way. Then the
        # PROVEN interact chain on whatever non-town waypoint the
        # stone-end census holds (claim(): the operable-bit repair,
        # the park walk, the hover grid class/uid verify, ARMER
        # 0x45bf40 + DRAINER 0x47d470 with the bounded escalation).
        if args.resume:
            pplayer, spawn_r = hero_pos("resume")
            log(f"[resume] aims {RESUME_FENCE} then {RESUME_STONE}; "
                f"spawn {spawn_r}; tries per leg {args.resume_tries}")
            # v22: THE CORRIDOR APPROACH — the direct two-aim resume
            # pins at the inner fence (run78: (5557,4783) for 45 min,
            # unkillable hero); the run61/69-proven corridor legs
            # (LADDER[:8] = a01,a02,c01..c06) arrive at the face
            # approach (5654,5054) instead. Each leg gated + the
            # bounded revive; a corridor death past the budget banks.
            if args.corridor_approach:
                for cli, (cx, cy) in enumerate(LADDER[:8]):
                    ctag = f"c{cli + 1:02d}"
                    if not resume_leg_gate(ctag):
                        log(f"[resume] dead past the revive budget in "
                            f"the {ctag} gate fight; banking")
                        break
                    if not walk_to(cx, cy, ctag, max_tries=8):
                        _, cend = hero_pos(ctag)
                        log(f"[resume] corridor leg {ctag} ENDED "
                            f"OFF-TARGET at {cend}; the next leg is "
                            "still attempted (the run61 legs self-"
                            "correct by absolute aim)")
                        if not alive_or_revive(ctag):
                            log("[resume] dead past the revive "
                                "budget mid-corridor; banking")
                            break
                    else:
                        log(f"[resume] corridor leg {ctag} ARRIVED")
            if not resume_leg_gate("fence"):
                log("[resume] dead past the revive budget in the "
                    "fence-leg gate fight; banking")
                leg1 = False
            else:
                leg1 = walk_to(*RESUME_FENCE, "fence",
                               max_tries=args.resume_tries)
            _, fence_end = hero_pos("fence")
            verdict1 = "ARRIVED" if leg1 else "ENDED OFF-TARGET"
            log(f"[resume] fence leg {verdict1} at {fence_end} — the "
                "x≈5700 refusal evidence if this pose pins at "
                "y≈5052, x<5714")
            step("shot fence-end", ["INPUT-SHOT"])
            census("fence-end")
            if not alive_or_revive("fence"):
                log("[resume] dead past the revive budget at the "
                    "fence leg; banking")
            elif not resume_leg_gate("stone"):
                log("[resume] dead past the revive budget in the "
                    "stone-leg gate fight; banking")
            else:
                leg2 = walk_to(*RESUME_STONE, "stone",
                               max_tries=args.resume_tries)
                _, stone_end = hero_pos("stone")
                verdict2 = "ARRIVED" if leg2 else "ENDED OFF-TARGET"
                log(f"[resume] stone leg {verdict2} at {stone_end}")
                if not alive_or_revive("stone"):
                    log("[resume] dead past the revive budget at the "
                        "stone leg; banking")
                else:
                    step("shot stone-end", ["INPUT-SHOT"])
                    _, wps_r = census("stone-end")
                    found = discover(wps_r)
                    pplayer, _ = hero_pos("claim")
                    if found is None:
                        log("[resume] no non-town waypoint unit in "
                            "the stone-end census — nothing to "
                            "interact with; banking")
                    elif not pplayer:
                        log("[resume] no pPlayer unit; cannot arm "
                            "the interact; banking")
                    else:
                        claim(f"wp{found[2]}", found, pplayer)
            log("[resume] two-aim experiment complete; yielding to "
                "the banking tail")
        # ---- phase 2: the census-driven exploration ladder -------------
        claimed = False
        prev_count = None
        last_end = None
        zero_gain_legs = 0
        li = 0
        # v14: never in resume mode — the surgical resume's two aims
        # are the whole experiment; the ladder adds legs the brief
        # excludes.
        while li < len(LADDER) and not args.resume:
            lx, ly = LADDER[li]
            if time.time() - t0 > args.deadline:
                log(f"[explore] deadline before leg r{li + 1:02d}; "
                    "yielding to the banking tail")
                break
            pplayer, pose = hero_pos(f"pre-r{li + 1:02d}")
            if not pplayer or pose is None:
                log(f"[explore] no player unit before r{li + 1:02d} "
                    "(load/death?); waiting it out")
                wait_presents(240)
                pplayer, pose = hero_pos(f"pre-r{li + 1:02d}b")
                if not pplayer or pose is None:
                    log("[explore] player unit never returned; banking")
                    break
            tag = f"r{li + 1:02d}"
            if last_end is not None and abs(pose[0] - last_end[0]) <= 2 \
                    and abs(pose[1] - last_end[1]) <= 2:
                # the hero did not move since the previous leg ended:
                # stalled ground or a fight — take the world-frame
                # evidence shot (the run56 death was invisible to the
                # pose reads: a corpse answers the accessors)
                log(f"[explore] STALL at {pose} before {tag}; evidence "
                    "shot")
                step(f"shot {tag}-stall", ["INPUT-SHOT"])
            # v14: THE LEG-START HP GATE (the backstop) — below 60% hp
            # the adjacent pack is engaged (bounded choke fight) BEFORE
            # the march: run69 died 3/3 marching INTO the class-37 face
            # pack at 15-18/55 hp; a leg never starts while dying. With
            # the v14 pool this should stay silent; when it fires on a
            # plain stretch (no live monster within 45 subtiles) the
            # choke protocol answers "no fight" and the leg marches.
            hp_g, mx_g = hero_hp(tag)
            if mx_g and hp_g and hp_g * LEG_HP_GATE_DEN \
                    < mx_g * LEG_HP_GATE_NUM:
                log(f"[{tag}] leg-start HP gate: "
                    f"{(hp_g >> HP_SHIFT)}/{(mx_g >> HP_SHIFT)} hp "
                    f"< {LEG_HP_GATE_NUM * 100 // LEG_HP_GATE_DEN}% — "
                    "engaging before the march")
                if choke_protocol(tag) and not alive_or_revive(tag):
                    break
            walk_to(lx, ly, tag)
            _, end = hero_pos(tag)
            # v12: THE DEATH DETECTOR after every leg — the accessors
            # answer a corpse, so the HP read is the only honest
            # witness; a caught death is revived (bounded) and the
            # ladder restarts from its first leg in town.
            if not alive_or_revive(tag):
                break
            if li > 0 and end is not None and end[0] < 5520 \
                    and end[1] < 4800:
                # a revive landed the hero back in town mid-ladder:
                # restart from the proven first leg (fresh ground truth
                # — the absolute ladder re-walks the proven exit)
                log(f"[explore] town pose {end} at leg r{li + 1:02d}; "
                    "ladder restart from a01")
                li = 0
                last_end = None
                zero_gain_legs = 0
                continue
            # v12: consecutive zero-gain LEGS — the fight/choke class
            # (runs 63/66: micro-jitters and short recovery steps never
            # left melee range; the pack at the corridor mouth killed
            # run66). From the 1st pinned leg: THE CHOKE FIGHT (inside
            # the mouth zone) then one BIG escape leg — E above y 4800
            # (the moor E of the mouth is proven open: run60's
            # (5749,4668)/(5756,4659)), N below (back up the proven
            # corridor). From the 2nd: the death probe — a corpse
            # answers the accessors (run66 ghost-walked to its kill).
            if last_end is not None and end is not None \
                    and abs(end[0] - last_end[0]) \
                    + abs(end[1] - last_end[1]) < 3:
                zero_gain_legs += 1
            else:
                zero_gain_legs = 0
            if zero_gain_legs >= 1 and end is not None:
                if CHOKE_ZONE[0] <= end[0] <= CHOKE_ZONE[2] \
                        and CHOKE_ZONE[1] <= end[1] <= CHOKE_ZONE[3] \
                        and choke_protocol(tag):
                    log(f"[{tag}] choke dash: re-aiming {lx},{ly} "
                        "permissive through the pack")
                    walk_to(lx, ly, tag + "-dash", max_tries=8,
                            permissive=True, wait_p=140)
                    _, end = hero_pos(tag)
                    if not alive_or_revive(tag):
                        break
                if end is not None:
                    ex, ey = (end[0] + 45, end[1]) if end[1] < 4800 \
                        else (end[0], end[1] - 45)
                    log(f"[{tag}] zero-gain leg {zero_gain_legs}; "
                        f"ESCAPE leg to ({ex},{ey})")
                    walk_to(ex, ey, tag + "-escape", max_tries=8)
                    _, end = hero_pos(tag)
                    if not alive_or_revive(tag):
                        break
            if zero_gain_legs >= 2 and end is not None:
                log(f"[{tag}] still pinned after the escape; death probe")
                step("key ESCAPE", ["INPUT"])
                wait_presents(12)
                step(f"shot {tag}-deathprobe", ["INPUT-SHOT"])
                step("key ESCAPE", ["INPUT"])
                wait_presents(12)
                _, end2 = hero_pos(tag)
                if end2 and end2[0] < 5520 and end2[1] < 4850 \
                        and end[0] >= 5520:
                    log(f"[{tag}] CORPSE REVIVED to town {end2}; "
                        "banking the tail")
                    break
                if end2 is not None:
                    end = end2
            if end and end[0] <= 5575 and end[1] >= 4700:
                # the town's SE inner-fence band (runs 57-59 pinned here
                # for whole legs; the r59-r04map frame shows the hero ON
                # the palisade inner face with the "Rogue Encampment"
                # label up). The exit run56 stumbled through is the
                # N-slide to y~4720 where E broke: aim that gap pose.
                log(f"[{tag}] inner-fence pose {end}; N-gap unstick")
                walk_to(5570, 4720, tag + "-gap", max_tries=4)
                _, end = hero_pos(tag)
            last_end = end
            objects, wps = census(tag)
            if prev_count is not None and len(objects) > prev_count * 1.5:
                # a big unit-count jump = new rooms (a level entry?):
                # banner + automap evidence right away
                step(f"shot {tag}-banner", ["INPUT-SHOT"])
                if ANCHORS:
                    anchor(f"{tag}-entry-map")
            prev_count = len(objects)
            found = discover(wps)
            if found is not None:
                log(f"[explore] DISCOVERY at leg {tag}: {found}")
                if time.time() - t0 > args.claim_latest:
                    log("[explore] too late to claim; banking the tail")
                    break
                pplayer, _ = hero_pos("claim")
                if pplayer:
                    claim(f"wp{found[2]}", found, pplayer)
                    claimed = True
                break
            if ANCHORS and li % 2 == 1:
                anchor(f"{tag}-map")
            li += 1
        if not claimed:
            log("[explore] no non-town waypoint unit discovered this "
                "run; banking")

        # ---- the proven save-and-exit tail ------------------------------
        if not args.no_tail:
            save_path = os.path.join(run_dir,
                                     "sandbox/Diablo II/Save",
                                     "FleetHero.d2s")

            def save_hash():
                try:
                    return hashlib.sha256(
                        open(save_path, "rb").read()).hexdigest()
                except OSError:
                    return None

            before = save_hash()
            step("key ESCAPE", ["INPUT"])
            wait_presents(8)
            step("shot g4-menu-check", ["INPUT-SHOT"])
            step("click 355 255", ["INPUT"])
            wait_presents(60)
            step("shot g5-after-save", ["INPUT-SHOT"])
            deadline = time.time() + 30
            while time.time() < deadline and save_hash() == before:
                time.sleep(2)
            if save_hash() == before:
                log("[tail] save unchanged; the ESC+click retry ladder "
                    "fires once")
                step("key ESCAPE", ["INPUT"])
                wait_presents(8)
                step("click 355 255", ["INPUT"])
                wait_presents(60)
                step("shot g7-after-save2", ["INPUT-SHOT"])
            step("log WP56-TAIL-DONE", ["INPUT"])
            log(f"[tail] done; save "
                f"{'CHANGED' if save_hash() != before else 'UNCHANGED'}")
        return 0
    except FifoDead as e:
        log(f"WP56-ABORT: {e}")
        return 2


if __name__ == "__main__":
    sys.exit(main())
