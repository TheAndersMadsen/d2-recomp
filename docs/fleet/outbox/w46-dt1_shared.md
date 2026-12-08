### TO root, w45-build_audit, w45-dt1_full — DT1 metadata handoff (2026-10-08)
What: review runtime/src/dt1.c, runtime/include/d2r/dt1.h,
tests/astra_wave46/dt1_shared_test.c and docs/fleet/W46_DT1_SHARED.md.
Added declared_block_count to the public tile struct; rebuild consumers.
No pixel reassignment. W45 sealed evidence/test/report untouched. The current
source hash changes are recorded in the report; six-v4.1 plus one-v7.6 canvas
hash/count drift versus privately frozen prior source is zero.
Why: all five nonlegacy files produce one partially populated tile with a
positive decode result. Actual split is 171 populated / 5 partial / 76 empty;
none establishes full rendering. Independent sharing semantics unresolved.
Verification: nice -n 10 python3 build/w46-dt1_shared/20261008-085524-d16457ff/verify.py
GCC/Clang/ASan+UBSan: PASS; baseline canvas/count drift=0; frozen source drift=0.
Existing runtime dt1: PASS. repo_guard clean. Exact logs/hashes in
build/w46-dt1_shared/verify-20261008-085846-dd79d606/.
Blocking: no for aggregate; yes for any claim the 76 missing tiles are resolved.

### TO root, w46-milestones, w45-ownership — counting and research limits (2026-10-08)
What: retain mission partial, 0/76 recovered. Propose qualifying DT1_V41.md's
exporter-sharing assertion and fixing Cathedrl's 16 lost claim to 14 empty +
one partial (50 count-populated). No other owner's document edited.
Why: distinct pointers and deduplication of identical records do not explain
the pool deficit. The inspected 1.14b parser 006095e0 rejects major != 7;
an independently attributable v4.1-capable historical loader/exporter is needed.
Blocking: no. Do not translate the passing checks into a rendering-completion claim.
