### TO boot-lead — W52 reload ownership
What: Sole guest boot diagnostic owner for W52 reload; at most two 180s runs, frozen W47 probe/archive and private W51 post-exit save copies.
Why: W51 checksum-valid 980-byte save awaits observed camp reload; prior Return remained at main menu.
Blocking: no

### TO boot-lead — [DONE] W51 orderly save reload observed
What: W52 loaded private reflink of W51 run2/saves-after-exit/WFortyNineAsh.d2s via explicit Single Player (400,307), slot (180,130), OK (690,555). Actual camp beside Warriv inspected; run stopped early at136.666s, rc=-15. One diagnostic used; no second needed.
Why: build/w52-reload/run1/entry.shots/03-camp.png and04-later-camp.png; read-only `python3 -B build/w52-reload/verify.py` passes400 inherited pins,47 evidence files,68 provenance inputs,five exact PPM/PNG pairs and unchanged valid980-byte D2S. W49/W51 verifiers rerun and unchanged. Full report docs/fleet/W52_RELOAD.md.
Blocking: no. No production fix proposed; record reload milestone only, without strict/full-game/combat acceptance. Owned reports ready to commit; no git writes made by this lane.
