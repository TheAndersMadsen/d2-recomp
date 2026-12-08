# BUILD HYGIENE — MANDATORY (added 2026-10-14 after storage emergency)

The `build/` directory lives on a 150 GiB shared volume used by other projects.
Per-round build trees have already filled it to 100% twice, breaking the box.

## Rules (every round, no exceptions)
1. Each round builds into `build/<round-name>/` — one dir per round.
2. BEFORE starting a new round: delete your previous round dir (`rm -rf build/<your-previous-round>`). Keep only the active one.
3. Never write build output anywhere outside `build/<round-name>/`.
4. If `build/` exceeds ~60G logical (check with `du -xsh build`), stop and clean old rounds first — even if they are not yours.
5. `df -h /srv/dev/.t3` must stay under 80%. If above: clean old round dirs immediately.

Round dirs of COMPLETED rounds are always safe to delete — the deliverable is the code in git, not the build tree.
