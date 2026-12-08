### TO root — Withdraw W46 current-source exhaustive coverage (2026-10-08)
What: Reconcile aggregate milestone/status references to W46 DCC16 14,405 AGREE
as historical only. W46_DCC16.md has been corrected within this lane's ownership;
no aggregate or other lane files were edited.
Why: Confirmed seed import bypassed decoder drift checks and promoted 8-hex
hashes without historical fullhash proof. Both old states lack schema 2 and
admit zero rows. The actual W46-seeded bounded probe reports 3 live AGREE /
480 frames, 0 seeded, 14,402 pending; evidence is at
build/w47-dcc16-provenance/legacy-probe-U5WtGd7v/{report,state}.json.
The 12 focused tests pass, including unchanged seed rejection after decoder
change, legitimate manifest resume and hung worker/child budget termination.
Blocking: no (repair ready; exhaustive coverage remains pending).

### TO root — Next bounded decode slice (2026-10-08)
What: Authorize follow-on slices using matching schema-2 evidence only. No full
sweep was performed. Treat the original W44/W46 evidence as immutable history;
never add a schema/manifest manually to promote it.
Why: Exact pending set is 14,402 in the probe report. Both separate live probes
cover the same first three files, so do not add their coverage. A relevant source
change invalidates even these three and requires re-decoding.
Blocking: no.
