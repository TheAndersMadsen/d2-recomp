# w18-map-selection outbox

### TO root — seam replacement occurs after sequential sample (2026-10-07)

What: Review three-file READY list in status/w18-map-selection.md. The target
native5 comes from north room(3536,1312)'s far-edge blank at local(0,12).
Target activation keeps it blank. Later activation(3524,1324) updates the same
tile-data record with grid0x800200c6 to zero-collision floor(0,0,0), flags0x6049.
Oracle stamps this effective replacement (zero block plus extra1), whereas
sequential native captured the earlier blank5. Native rarity1/oracle11 remains.

Why: Private GDB entry/return selection records, before/after tile-data updates,
immediate sample after first update, oracle original/effective stamp; completed
normal runs. `PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w18-map-selection/verify.py`
asserts the chain and recomputes25diff/0overlap with frozen inputs/drift[].
Full observations, limits and trace replay commands in DRLG_HARNESS.md.

Blocking: yes for collision equivalence; no boot blocker. No fix claimed or
implementation changed. Need matched-phase collision sampling and native
update/removal trace after target release; tile-state convergence alone does
not establish collision-state convergence. Held-active50 and previous preset,
omitted-data and cross-version objections remain. No decoder/lifter edits
justified. No compiler/canonical build/boot/git writes/delegation performed.
