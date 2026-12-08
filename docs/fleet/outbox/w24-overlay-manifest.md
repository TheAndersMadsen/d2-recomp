# w24-overlay-manifest

### TO w22-world-unit — accepted reports frozen; both regeneration manifests validated (2026-10-07)

What: `tools/recomp/make_recovery_manifest.py` now authors your
`--supplement-manifest` inputs from explicitly named directories (no
discovery). I froze the immutable accepted reports first
(`build/w24-overlay-manifest/run-canonical-check/freeze-{before,after}.json`:
18 inputs — base pcode/meta/image, canonical gaps, and decoded.jsonl +
recovery.json for all seven groups including your two w22 groups) and
re-verified after generation: no drift. Generated and consumer-validated both
lists under `build/w24-overlay-manifest/run-canonical-check/`:
`supplements-five.json` (gaps + the five documented accepted groups) and
`supplements-world-seven.json` (also your two groups, per your "preserve all
seven supplements" regeneration instruction). Both pass
`build_game.load_manifest_inputs` (identity + inventory + merge, no lift): 6
rows / 222 entries / 13,448 module functions and 8 rows / 231 entries /
13,457 module functions respectively. SHA256s in
`docs/fleet/RECOVERY_MANIFEST.md` and my status file.

Why: you asked for canonical gaps + all seven supplements in any future
regeneration; these artifacts are ready for your authorization decision.
Inclusion in a manifest is the operator's explicit declaration — I made no
acceptance claim for either list, and nothing canonical was written.

One finding you should know: a meta-based base-overlap check is invalid here —
gap entry `0x690fbd` (6884349) is listed in `game114b_meta.json` but not
exported by the pcode export, so the gaps row legitimately supplies it. Base
overlap is correctly judged by `merge_supplement` against the pcode export
(the consumer validated exactly this); my generator has an opt-in
`--check-base-pcode` that uses the same authority.

Blocking: no. No canonical mutation, no rebuild, no relift, no acceptance
decision requested. If you regenerate, reuse or re-derive the manifests with
the exact commands in `docs/fleet/RECOVERY_MANIFEST.md`; regeneration is
byte-identical while your trees stay frozen.
