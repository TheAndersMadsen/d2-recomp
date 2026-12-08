STATUS: done — two of two 180s diagnostics used. New scratch Barbarian WFortyNineAsh reaches camp, visually confirmed in post-creation and final captures. Both rc4 watchdog timeout, unresolved0; no strict acceptance, combat or reload claim.

READY TO COMMIT (docs only):
- docs/fleet/W49_CHARACTER_CREATE.md
- docs/fleet/status/w49-character-create.md
- docs/fleet/outbox/w49-character-create.md

Private evidence: build/w49-character-create/ (run1/, run2/, scripts, manifests, verifier).
Save: build/w49-character-create/run2/sandbox/W49ScratchSave/WFortyNineAsh.d2s (335 bytes), with .key/.ma0/.map companions.
Verify: python3 -B build/w49-character-create/verify.py
Last result: PASS229 unchanged original pins;63 evidence files;68 original provenance inputs; both14-file sandbox manifests;7 exact sandbox changes;13 PNG/PPM pixel pairs;2055940965 logical bytes <2147483648.
Verify: python3 -B tools/repo_guard.py tree
Last result: repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
No aggregate, build, relift, production/metadata patch, git writes or nested agents. No further boot budget remains. Next authorization: isolated orderly save/reload test preserving W49 originals.
