# REPOINT_114D_CORPUS_AND_MP — 1.14d Unicorn difftest (V8), native 1.14d↔1.14d TCP/IP multiplayer, and live 1.14d C asset decoders

Lane: `w94-corpus114d` (wave 94, 2026-12-07).  
Target: Diablo II: Lord of Destruction **1.14d** monolith `priv/game/1.14d/Game.exe` (`631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`, 3,618,792 B), lifted static archive `build/w94-100pct/lift/game/libgame114d.a` (`68c61c693cf0d8b311a5e4e50315da04d7f7f1a9acf60704e7f8bc883867c26c`), proven 1.14d `patch_d2.mpq` (`551740407e1f9d1f300d2ede505233ba4e6ba8b10a58268f74c2bbddf09a86d9`), and `D2.LNG` (`443b06d96aea1465b43f25c7921c9e4ea5ee391fed79108b461e232321f77433`).

All scratch/build outputs live strictly under `build/w94-100pct/corpus114d/`. No Blizzard bytes enter tracked files.

---

## 1. REPOINT_114D V8 — 1.14d Unicorn Differential Verification

Executed `tools/recomp/difftest/run.py` on ARM64 Linux using the local Python 3.12 interpreter (`/home/anders/.local/share/mise/installs/python/3.12.16/bin/python3.12`, `PYTHONPATH=~/.local/lib/python3.12/site-packages`, Unicorn 2.1.4, Capstone 5.0.7) against:

- PE: `priv/game/1.14d/Game.exe` (`631066c1…`)
- P-code: `build/w94-100pct/lift/ghidra/pcode.jsonl` (`15610b5aa4a8…`, 14,413 functions)
- Meta: `build/w94-100pct/lift/ghidra/meta.json` (`ba0b8d4933d9…`)
- Lifter/runtime hash: `11955fa18566` (`tools/recomp/pcodelift.py` sha256 `9fbe9f75ea220135…`)
- Flags: `--no-supplement --seeds 4 --jobs 3 --cache-dir "" --prefix 20001`

### 1.1 Pinned 1.14d AnimData Consumer Chain (10/10 VERIFIED-IDENTICAL)

Matches the frozen oracle in `docs/fleet/ANIMDATA_CONSUMER_DIFFTEST.md`: **10/10 functions, 40/40 seeds PASS, 0 mismatches, 0 traps, 0 errors**. Mean oracle instruction coverage **61.8%** (2 functions 100% covered; 7 of 10 with ≥1 seed running to function end). Report: `build/w94-100pct/corpus114d/difftest-animdata/report.json`.

| Entry | Role | Group | Ops | Insns | Oracle Insn Cov | Seeds Pass | Verdict |
|---|---|---|---:|---:|---:|---:|---|
| `0x00611d20` | table getter | leaf | 4 | 2 | 100.0% | 4/4 | **VERIFIED-IDENTICAL** |
| `0x00620f00` | unit record cache | nonleaf | 91 | 27 | 70.4% | 4/4 | **VERIFIED-IDENTICAL** |
| `0x00623f50` | Units.cpp apply | nonleaf | 1866 | 386 | 17.1% | 4/4 | **VERIFIED-IDENTICAL** |
| `0x0062a710` | duration gate | nonleaf | 514 | 108 | 46.3% | 4/4 | **VERIFIED-IDENTICAL** |
| `0x00650f00` | monstats precompute | nonleaf | 519 | 103 | 19.4% | 4/4 | **VERIFIED-IDENTICAL** |
| `0x0066a770` | loader | nonleaf | 223 | 55 | 80.0% | 4/4 | **VERIFIED-IDENTICAL** |
| `0x0066a8f0` | lookup | nonleaf | 328 | 70 | 48.6% | 4/4 | **VERIFIED-IDENTICAL** |
| `0x0066a9b0` | compose wrapper | nonleaf | 153 | 41 | 95.1% | 4/4 | **VERIFIED-IDENTICAL** |
| `0x0066aa20` | speed writer | nonleaf | 130 | 36 | 100.0% | 4/4 | **VERIFIED-IDENTICAL** |
| `0x0066aa80` | query | nonleaf | 172 | 44 | 40.9% | 4/4 | **VERIFIED-IDENTICAL** |

### 1.2 `gameexe114d` Verified Leaf Corpus (19/19 VERIFIED-IDENTICAL)

Matches the frozen 19-function verified set in `docs/reversing/GAMEEXE_CORPUS.md` (`0x413f30..0x6735f0`): **19/19 functions, 76/76 seeds PASS, 0 mismatches, 0 traps, 0 errors**. Mean oracle instruction coverage **48.8%** (exact match to `GAMEEXE_CORPUS.md`'s 48.8%; 18 of 19 with ≥1 seed running to function end; wall time 2.2 s). Report: `build/w94-100pct/corpus114d/difftest-gameexe19/report.json`.

| Entry | Ops | Insns | Cov | Seeds | Entry | Ops | Insns | Cov | Seeds |
|---|---:|---:|---:|---:|---|---:|---:|---:|---:|
| `0x00413f30` | 2445 | 188 | 83.0% | 4/4 PASS | `0x0054e2a0` | 379 | 64 | 23.4% | 4/4 PASS |
| `0x004502a0` | 292 | 78 | 59.0% | 4/4 PASS | `0x0056c8e0` | 497 | 96 | 21.9% | 4/4 PASS |
| `0x00474c00` | 912 | 108 | 10.2% | 4/4 PASS | `0x005a0930` | 380 | 68 | 32.4% | 4/4 PASS |
| `0x0047e8b0` | 337 | 74 | 75.7% | 4/4 PASS | `0x005be020` | 638 | 107 | 97.2% | 4/4 PASS |
| `0x004b2250` | 70 | 50 | 98.0% | 4/4 PASS | `0x005bfda0` | 508 | 69 | 34.8% | 4/4 PASS |
| `0x004bea50` | 402 | 69 | 39.1% | 4/4 PASS | `0x005e0390` | 165 | 35 | 77.1% | 4/4 PASS |
| `0x004e0370` | 204 | 73 | 19.2% | 4/4 PASS | `0x0063b340` | 682 | 123 | 68.3% | 4/4 PASS |
| `0x004f7580` | 810 | 185 | 24.3% | 4/4 PASS | `0x006540c0` | 601 | 90 | 48.9% | 4/4 PASS |
| `0x00524540` | 1290 | 192 | 92.7% | 4/4 PASS | `0x006735f0` | 1167 | 178 | 6.7% | 4/4 PASS |
| `0x00533a70` | 623 | 101 | 15.8% | 4/4 PASS | | | | | |

**Combined V8 roll-up:** **29/29 functions (116/116 seeds) VERIFIED-IDENTICAL**, 0 divergences, 0 traps, 100% agreement with frozen 1.14d corpus reports.

---

## 2. Real 1.14d ↔ 1.14d Native TCP/IP Multiplayer Loopback Verification

Executed a two-process **1.14d ↔ 1.14d** native TCP/IP session on ARM64 Linux (`build/w94-100pct/corpus114d/tcpip-114d/`), using the 1.14d `boot_probe` (`c145297f5d16…`, linked against `libgame114d.a` `68c61c69…` and real `runtime/src/winsock_adapters.c`), `priv/game/1.14d/Game.exe` (`631066c1…`, `--entry 0x682985`), and the full 1.14d MPQ stack (`patch_d2.mpq` `55174040…`).

### 2.1 Containment & Setup

- Isolated `unshare -rn` network namespace (`interfaces: ["lo"]`, `addresses: ["127.0.0.1/8", "10.80.0.1/32"]`, `external_udp_connect: "ENETUNREACH"`).
- `D2R_WINSOCK_MODE=real`, `D2R_WINSOCK_ALLOW=127.0.0.0/8,10.80.0.1/32`, `--winsock real --winsock-log-fd <fd>`.
- Two separate OS processes: `host` (PID 1926158, seeded with 1.14d `FleetHero` Barbarian) and `join` (PID 1926165, fresh Save dir, created `JoinSorc` Sorceress).

### 2.2 Live Socket & Protocol Evidence (`tools/mp/wslog.py`)

- **Host listen & accept:** `bind 0.0.0.0:4000` (rc 0) → `listen` (backlog 25, rc 0).
- **3 TCP connections paired byte-identically (`identical=True`, `violations=0`, `blocked=0`, `ok=True`):**

| Pair | Endpoints | C→S | S→C | Protocol Highlights |
|---|---|---|---|---|
| Host self-client (`host:53000001` ↔ `host:53000002`) | `10.80.0.1:53458 → 10.80.0.1:4000` | 734 B, 30 pkts | 3,854 B, 320 frames | `0x67` create-game, `0x6d`, `0x6c`×2, `0x6b`, keepalives; S→C `0xaf` |
| Join probe (`join:53000000` ↔ `host:53000003`) | `127.0.0.1:37584 → 127.0.0.1:4000` | 0 B | 2 B (`0xaf 0x01`) | Probe handshake on IP OK |
| Join game (`join:53000001` ↔ `host:53000004`) | `127.0.0.1:41186 → 127.0.0.1:4000` | 465 B, 10 pkts | 1,522 B, 67 frames | `0x68` join (`game_version=14`, `character_class=1` Sorceress, `locale=0`), `0x6d`, `0x6c`×2, `0x6b`, keepalives; S→C `0xaf` |

### 2.3 Viewed Screenshots (all under `build/w94-100pct/corpus114d/tcpip-114d/`)

- `host/shots/04-h04_host_world.png`: Host `FleetHero` (Barbarian) in the 1.14d Rogue Encampment next to Warriv.
- `join/shots/03-j03_join_world.png`: Joiner `JoinSorc` (Sorceress) in the exact same 1.14d Rogue Encampment standing next to `FleetHero` and Warriv.
- `host/shots/05-h05_host_sees_join.png`: Host sees `JoinSorc` standing right next to `FleetHero`.
- `host/shots/06-h06_host_party.png`: Host Party screen (`FLEETHERO`) lists `JoinSorc / Sorceress / Lvl: 1 / INVITE`.
- `join/shots/04-j04_join_party.png`: Join Party screen (`JOINSORC`) lists `FleetHero / Barbarian / Lvl: 1 / INVITE`.

### 2.4 Clean Teardown & Zero Traps

Both processes exited **6** (clean `stop` teardown), zero traps, zero unresolved guest dispatch targets, zero blocked egress attempts:

```text
host: TEARDOWN reason=stop quiesce=ok threads=7 parked=6 in_other_imports=1 untracked=0 waited_ms=76
      TEARDOWN winsock-reset live_before=3 depth_before=2 live_after=0 depth_after=0 blocked=0 log_events=816 log_errors=0
      TEARDOWN iocp-reset done / END
join: TEARDOWN reason=stop quiesce=ok threads=5 parked=3 in_other_imports=2 untracked=0 waited_ms=65
      TEARDOWN winsock-reset live_before=1 depth_before=2 live_after=0 depth_after=0 blocked=0 log_events=98 log_errors=0
      TEARDOWN iocp-reset done / END
```

---

## 3. Real 1.14d Native C Asset Decoder Verification

All native C unit tests and real-asset smoke checks were built strictly under `build/w94-100pct/corpus114d/asset-tests/` and executed against the live `priv/game/1.14d/` install:

| Test / Tool | Live 1.14d Target | Result |
|---|---|---|
| `lng_test` | `priv/game/1.14d/D2.LNG` (1,536 B, 2 resource leaves, msg IDs `0xEFFF0001..0xEFFF0008`) | **PASS** (10,593 checks) |
| `tbl_test` | `priv/game/1.14d/D2.LNG` (MZ/PE header, 2 sections) + synthetic TBL suite | **PASS** (620 checks) |
| `pe_image_test` + `pe_114d_check` | `priv/game/1.14d/Game.exe` (3,618,792 B → base `0x00400000`, `size_of_image=0x5BA000`, `entry=0x00682985`, 5 sections `.text/.rdata/.data/.rsrc/.reloc`, 371 thunks) | **PASS** (0 traps) |
| `mpq_test` (synthetic + live) | `d2data.mpq`: **10,814/10,814** extracted (0 failed, 362,029,461 B)<br>`patch_d2.mpq`: **1,190/1,190** extracted (0 failed, 21,815,651 B)<br>`d2video.mpq`: **16/16** extracted (0 failed, 441,566,937 B)<br>`d2exp.mpq`: **9,851/9,855** extracted (4 known retail-CD corrupt `4X` object DC6 entries; 318,833,305 B) | **PASS** (synthetic + all valid live entries) |
| `dc6_test` | Synthetic suite + real 1.14d `data\global\ui\FrontEnd\D2logoFireLeft.dc6` (frame 0/30, 170×155, `idxhash=d6ef1959`) | **PASS** |
| `dcc_test` | Synthetic suite + real 1.14d `data\global\chars\SO\HD\SOHDLITA11HS.dcc` (v6, 16 dirs, 20 frames/dir, `streams_exact=1`, 20 frames decoded) | **PASS** |
| `dt1_test` | Synthetic suite + real 1.14d `data\global\tiles\ACT1\OUTDOORS\Outdoor1.dt1` (432,252 B, v4.1, 54 tiles decoded) | **PASS** |
| `ds1_test` | Synthetic suite + real 1.14d `data\global\tiles\ACT1\TOWN\townE1.ds1` (57,691 B, v18, 57×41, 43 objects, 5 NPCs, 3,139 nonzero cells, `layerhash=40326b53`) | **PASS** |
| `animdata_test`, `cof_test`, `d2pal_test`, `pl2_shade_test` | Full native C unit suites (`pl2_shade`: 127,487 checks) | **PASS** |
| `tests/astra_wave18/cine_verify.py` | Live `priv/game/1.14d/d2video.mpq` → `data\local\video\New_Bliz640x240.bik` (90 frames, `last_pts=7.42`, non-uniform video + non-silent PCM WAV) + `cine_test` (6,743 checks × 4 configs: GCC/Clang × normal/ASan+UBSan) + lifecycle probe (316 checks × 4) + `-Wconversion` | **PASS** (0 failures) |
