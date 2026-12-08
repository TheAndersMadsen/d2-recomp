# outbox: glm2-wav-stratum-resweep (wave 44, bench #21, relaunch r2)

## FILES

- `tests/glm_wave2/wav_stratum_resweep_test.py` — census driver + suite
  (authored by r1; handle-hygiene fix `open_sandbox` -> `(archive, fh)`
  landed committed by r3; NOT modified by this session; validated here
  15/15 OK including `-W error::ResourceWarning`)
- `docs/fleet/WAV_STRATUM_RESWEEP.md` — results doc (70 lines)
- `docs/fleet/status/glm2-wav-stratum-resweep.md` — status, finished
- `docs/fleet/outbox/glm2-wav-stratum-resweep.md` — this report
- Evidence (gitignored, under `build/glm2-wav-stratum-resweep/`):
  `census-r3-pass-001.{json,md}`, `census-r3-pass-002.{json,md}`,
  `runs.jsonl`, `state.json` (= r3-pass-002 per-file rows), `state.json`
  provenance logs `r3-pass-00{1,2}.log`, sandbox copies, historical
  partials `state-run-001.json` (r1) / `state-r2-pass-001.json` (r2).

## VERIFY

All commands run in the r2 session against the landed evidence:

    $ python3 tests/glm_wave2/wav_stratum_resweep_test.py -v
    Ran 15 tests in 5.682s
    OK                                    # Tier A 7 + Tier B 8, 0 skips

    $ python3 tools/repo_guard.py tree
    repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

    $ make poc test runtime; echo "exit=$?"
    exit=0                                # 72 PASS lines, tail: PASS runtime/winshim

Census result (both fresh passes identical — from runs.jsonl):

    tag=r3-pass-001 digest=18f5fe1cf32ee87c…78704
      totals={wavs 4402, decode_ok 4402, decode_reject 0, extract_err 0}
      spot={n 80, exact 80, ima 0, byte_diff 0, reject 0}
    tag=r3-pass-002 digest=18f5fe1cf32ee87c…78704   (identical)

Per-archive: d2sfx 2328/2328 OK attrs na-zero; d2xtalk 476/476 OK attrs
stale (476/476 crc mismatch — installer-built, classified not failed);
d2speech 1565/1565 OK attrs na-absent; d2music 33/33 OK attrs na-absent.
Zero failures to classify; classification machinery proven by Tier A
authored negatives (FORMAT/TRUNCATED/CORRUPT/UNSUPPORTED).

Extra gate-reads beyond the suite: r3 logs contain no `resume: loaded`
(two genuinely fresh single-process passes, sequential timestamps
21:42 / 22:18, elapsed 1473 s vs 2060 s); the largest NON-spot file per
archive re-decoded fresh — all MATCH size+sha256+fnv+verdict (incl.
d2music jungle.wav 40.69 MB).

## STATUS

done. Evidence bar met in full: census table (archive x count x
decode-ok x crc-class), >=60-file roundtrip spot tier at 100% (80/80
EXACT), decode-failure classification (vacuously zero failures; buckets
proven on authored fixtures), rerun stability x2 (per-file identity
digest + aggregate tables identical across two independent fresh
passes). Gates: suite green, `make poc test runtime` exit 0, repo_guard
clean. No Blizzard bytes in tracked files.

Relaunch note: r1 died mid-census (turn budget); the r2 background pass
was killed by a server restart 200 rows in; the r3 passes (same driver,
same lane build dir) completed the mission and r3 landed docs + a
handle-hygiene driver fix at HEAD. This session (r2, resumed after the
restart) found r3's landing on disk and, per the "gate-read the
deliverables before landing" lesson, verified it independently — logs
inspected for resumption markers, non-spot identities re-decoded live,
all gates re-run in-session, r3's ResourceWarning fix claim reproduced —
then refreshed the three docs with the same evidence and digest. No
census evidence was changed by this session; the r1/r2 partial states
remain on disk untouched.

## PROPOSALS

1. `docs/fleet/FLEET_WAVE44.md` (root): flip the bench #21 entry from
   INCOMPLETE to LANDED with the r3 digest + 4402/4402 headline.
2. `docs/fleet/WAVE44_PROGRESS.md` (dashboard owner): same landing note.
3. `docs/fleet/ASSET_SWEEP_FULL.md` (sweep owner): the WAV rows there
   predate the chain lift; the stratum is now 4402/4402 decode-OK —
   consider a one-line addendum pointing at WAV_STRATUM_RESWEEP.md so
   the two docs don't read as contradicting (old sweep's wav failures
   were pre-chain extraction limits).
4. `tools/mpq.py`: no change needed — 4,402 chained decodes, zero
   extract errors, including a 40.69 MB decompressed music track.

## NEXT

Fold the landed per-file WAV identity rows (state.json) into the
crc-identity three-tier state pattern (size -> probe -> CRC32) if the
sweep lanes want a single unified identity store; otherwise this lane
is terminal — the WAV stratum is fully characterized and the
huffman+ADPCM chain is proven at full-corpus scale (1.28 GB
decompressed, ~57 min/pass wall).
