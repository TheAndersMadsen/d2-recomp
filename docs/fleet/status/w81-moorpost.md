# w81-moorpost status

Task: round 2 — analyze w80-moor run2 (READ-ONLY) and produce
docs/fleet/MOOR_RUN2_ANALYSIS.md so the fleet can decide run3. Analysis only;
no source edits, no git writes. All commands `nice -n 10`.

Note: the previous round-2 attempt was interrupted AFTER writing most files
(not before, as the brief said). This round re-verified every claim in place
and corrected five errors found during independent verification (belt counts,
icon-drift numbers, r50 zero-movement, idle duration, orb/life claim).

## DONE (all steps complete)

- [x] docs/FLEET.md + docs/fleet/README.md read and followed.
- [x] run2 artifacts read in full: manifest.json, stdout.txt (4466 lines),
      sent.jsonl (50 sends), paths.txt (597 lines), stderr.txt, 230 files in
      shots/.
- [x] §3 leg table regenerated: `legs.py` -> 50 rows, matches MOOR_RUN2_ANALYSIS.md.
- [x] Automap shots inspected (31-map-r02, 59-map-r19, 70-map-r22, 88-map-r32,
      97-map-r38, 98-r38, 99-map-r39, 80-r2-status, 81-r28, 83-r29,
      124/127/131-map-r48/r49/r50, final frame) + label montage of all 34.
- [x] MOOR_RUN2_ANALYSIS.md complete (§0-§8) with corrections applied.
- [x] Outbox entry for root updated with corrected findings.

## Key verified results (commands + output)

```
$ tail -15 build/w80-moor/run2.runner.log
{"run": "run2", "rc": 4, "elapsed": 3600.036}
$ tail -6 build/w80-moor/run2/stdout.txt
PATHS lines=597
INPUT-STATS steps=2606 executed=2606
STATS import_calls=338452255 shim_calls=338452270 unresolved=0
FRAME written width=800 height=600 presents=179933 source=gdi-present
END
$ grep -n "LEG-r50\|INPUT done" build/w80-moor/run2/stdout.txt | tail -2
4244:INPUT 2605 line=973 LEG-r50 presents=82923
4245:INPUT done steps=2606 presents=82923
$ ls build/w80-moor/run2/shots/*map-r*.ppm | wc -l
34
$ awk '{print $2}' build/w80-moor/run2/paths.txt | sort | uniq -c | sort -rn | head -6
   98 RegOpenKeyExA / 96 RegCloseKey / 89 RegQueryValueExA /
   60 GetModuleHandleA / 56 GetFileAttributesA / 51 GetPrivateProfileIntA
   -> paths.txt is an API trace; NO position history (brief corrected).
```

Save forensics (d2s_stats.py + inline header diff):

```
seed: size 980 checksum_ok True {hp 55/55, stam 92/92, level 1}  (no exp field)
run2: size 985 checksum_ok True {hp 35/55, stam 90/92, level 1, exp 162}
header diffs in 0x00..0x2FD: only 0x8, 0xc-0xf, 0x30-0x32
lastplayed: seed 2026-10-10T23:24:43Z; run2 2026-10-12T05:52:50Z
waypoint block 0x1a9..0x1fa: equal to seed AND all-zero (81 bytes)
quest 0x81..0x1a9 and npc-intro 0x1fa..0x21a: byte-identical
```

Automap icon drift (programmatic; each icon = one 73-px orange blob):

```
map-r38: (326,99) (294,323)   map-r39: (351,79) (319,303)  -> drift (+25,-20) both
map-r48: (610,137)            map-r49: (653,101)           -> drift (+43,-36)
map-r50: (653,101)            == map-r49                   -> ZERO drift in r50
scene pixel-diff: r48->r49 27.7%, r49->r50 1.2% (advancing pairs are 23-34%)
-> leg r50's probe clicks produced NO net movement.
```

Detector + belt counter snippets (stdlib only, read-only on run2):

```python
import re
def read_ppm(p):
    d=open(p,'rb').read(); m=re.match(rb'P6\s+(\d+)\s+(\d+)\s+255\s', d)
    w,h=int(m.group(1)),int(m.group(2)); return w,h,d[m.end():]
def orange_blobs(path):           # icon centroids
    w,h,px=read_ppm(path); pts=[]
    for y in range(60,520):
        for x in range(0,800):
            o=(y*w+x)*3; r,g,b=px[o],px[o+1],px[o+2]
            if r>170 and 90<g<190 and b<80 and r-b>120: pts.append((x,y))
    blobs=[]
    for x,y in pts:
        for bl in blobs:
            if abs(x-bl[0]/bl[2])<25 and abs(y-bl[1]/bl[2])<25:
                bl[0]+=x; bl[1]+=y; bl[2]+=1; break
        else: blobs.append([x,y,1])
    return sorted([(round(a/c),round(b/c),c) for a,b,c in blobs if c>30],
                  key=lambda t:-t[2])
```

Belt potion counts (crops under build/w81-moorpost/png/): 4 at r01
(belt1-r01.png) -> 3 at r28 after `key 1` (belt1-r28.png) -> 2 from r35's
`key 2` onward (belt1-r39.png, belt-r48.png, belt1-r50.png, final frame).
Char panel r28 (80-r2-status.png): Experience 180 (digit zoom
exp-r28-zoom.png; "8" confirmed against known "86" in exp-r01after-zoom.png),
Life boxes 66 max / 42 current (life-r28-zoom.png; r01: 48 then 46).

## Corrections applied this round (vs the interrupted attempt's draft)

1. Belt counts: draft said 4 -> 2 (r28) -> 1 (map-r48); actually 4 -> 3 -> 2.
2. Icon drift r38->r39 was ~32 px (+25,-20 both icons), not ~60 px; r48->r50
   split into r49 movement (+43,-36) and r50 ZERO movement (draft claimed
   "still advancing right up to the last leg" — false).
3. Idle window is ~31.0 min (1859 s), not ~29.4.
4. "(life orb low ~25%)" replaced by panel numbers: Life 42/66 at r28 after
   the potion; damage trail 48 -> 46 -> 42.
5. §8 d2s_stats.py path now points at my copy build/w81-moorpost/d2s_stats.py
   (w80-moor's file is not mine; read-only).

## READY TO COMMIT

Files (all complete, verified):
- docs/fleet/MOOR_RUN2_ANALYSIS.md
- docs/fleet/status/w81-moorpost.md
- docs/fleet/outbox/w81-moorpost.md

Verify commands for the orchestrator:

```
nice -n 10 python3 tools/repo_guard.py tree        # must be clean
nice -n 10 python3 build/w81-moorpost/legs.py      # regenerates §3 table (50 rows)
nice -n 10 python3 build/w81-moorpost/d2s_stats.py \
  'build/impl-actexit/seed11/files/Diablo II/Save/FleetHero.d2s' \
  'build/w80-moor/run2/sandbox/Diablo II/Save/FleetHero.d2s'
```
