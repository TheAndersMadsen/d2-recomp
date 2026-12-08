### TO root — W48 Single Player class-selection proof (2026-10-08)
What: retain docs/fleet/W48_SINGLEPLAYER.md and build/w48-singleplayer/ evidence.
The SAME W47 frozen probe, with authored single-player.txt and isolated saves,
reaches Select Hero Class / Barbarian at presents 366 and 566; final 3838.
Why: visually inspected real 800x600 captures, all 12 steps, unresolved=0.
`python3 -B build/w48-singleplayer/verify.py` passes preserved inputs, sandbox,
evidence and pixel equality; one 180-second run, rc=4 timeout. Not strict startup
acceptance, no world-entry or save/reload claim, no canonical archive promotion.
Blocking: no. No production defect established; next scoped action is actual
character creation via existing authored single-player-create.txt in new scratch.
