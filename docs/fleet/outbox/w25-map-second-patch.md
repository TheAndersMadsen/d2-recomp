# w25-map-second-patch outbox

### TO root — second patch traced to overlapping clear versus final composition (2026-10-07)

What: Review documentation-only READY list in status/w25-map-second-patch.md.
Second patch world(17740,6560) starts5 and becomes0 during activation(3536,1300).
Native keeps self blank(3548,1312), but replaces western seam blank owned by
(3536,1312), local(12,0). Clear at0064d87b removes overlapping bits; zero restamp
and later6049flags do not recover them. Oracle instead final-ORs retained self
blank5 with western replacement1, producing5. Both native final tile records
match oracle retained fields, including second replacement rarity11.

Why: Three bounded frozen native runs, one oracle contributor run, native
first-cell watch and full patch snapshots; exact-original replay1842instructions,
22pages,nostubs,8GPR7flags334bytes agree. Offline replay and one-bit negative
control pass. Immediate25/final50/overlap0 preserved; full final grids=held.
23 frozen source/copy pairs drift[]. Focused private verifier, nine reader
tests and repo guard pass; exact commands/output in status and DRLG_HARNESS.

Blocking: yes for equivalence; no for boot. No owned harness defect established,
no C/reader/test edit or forced-parity patch. Next independently initialized
original entry state and explicit temporal oracle validation. The local causal
composition difference does NOT establish upstream initialization parity or
global oracle error. First-patch rarity/DS1/preset and other scope limits remain.
No runtime/lifter/CPU edits, compile, canonical build, boot, gitwrites, agents,
installs or schedules. All proprietary artifacts remain under own build dir.
