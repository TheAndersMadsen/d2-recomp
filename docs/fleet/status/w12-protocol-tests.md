# w12-protocol-tests — wave 12 (2026-10-07)

State: wave-12 rerun complete. All 32 passive/offline protocol tests pass,
fixture reproducibility proven byte-identical across independent generations,
static image facts reproduce with unchanged hashes, and the new concise
Host/Join acceptance procedure is published. No game, probe, or remote network
was executed — fixture checks only. No new protocol semantic uncertainty found.

## Inherited context

Predecessor net-protocol (wave 10) delivered the dissector, verifier, measured
1.14b facts and 32-test suite; its READY list is committed history. Its noted
aggregate failures (tests/claude_wave4/kernel32_sync_test.c and
tests/glm_wave1/files_adapter_test.c stale contract rows) are outside my
ownership and unchanged by me; w12-adapters inherits the earlier notifications.

## Last verified results (this wave)

`nice -n 10 make test-net` (log: build/w12-protocol-tests/run1/test-net.log):

```text
Ran 32 tests in 0.022s
OK
```

Fixture reproducibility — `tests/net/make_synthetic.py` run twice into
build/w12-protocol-tests/run1/repro/{a,b}; all four files byte-identical
(synthetic.pcap b8a202b4…, synthetic.cs bbf6c30a…, synthetic.sc b8c00c6e…,
synthetic-lengths.json 34677836…); independent dissections of both exits 0
with byte-identical 8-record JSONL (diff -q clean).

`nice -n 10 python3 tools/net/verify_image.py priv/game/1.14b/PC/Game.exe
--compare-114d priv/game/1.14d/Game.exe` (log: run1/image-facts.log): PASS;
1.14b SHA256 0680e266…, comparison 631066c1… — identical to predecessor's
recorded hashes; 113 C>S / 181 S>C sizes, canonical Huffman tree, handler
tables 174/175 and 91/103 all reproduce.

`python3 tools/repo_guard.py tree`:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## New deliverable

docs/fleet/NET_PROTOCOL_ACCEPTANCE.md — concise acceptance procedure for
future local same-version game Host/Join captures: fixture gate, hash freeze,
capture scope (loopback 4000, both host directions, session start→leave),
five acceptance checks (exit 0 with hash-gated table, expected 0xAF/0x68/0x6B
sequence both directions, symmetric action reflection, reproducibility,
repo_guard), and claim rules separating loopback same-version evidence from
cross-version/Battle.net/recomp claims. References only existing tools.

## READY TO COMMIT

- docs/fleet/NET_PROTOCOL_ACCEPTANCE.md (new)
- docs/fleet/status/w12-protocol-tests.md
- docs/fleet/outbox/w12-protocol-tests.md
- tests/net/test_dissect.py (inherited wave-10 file, untracked in git,
  unchanged this wave, green)
- tests/net/make_synthetic.py (inherited wave-10 file, untracked in git,
  unchanged this wave, green)

Verify commands:

```sh
nice -n 10 make test-net
python3 tools/repo_guard.py tree
```

(build/w12-protocol-tests/** is private/ignored evidence. tests/net/__pycache__
is ignored. tools/net/** and docs/reversing/MULTIPLAYER.md are predecessor
net-protocol ownership, listed in its own status, not mine.)

## Blockers / next

- Actual Host/Join acceptance remains blocked on a working native game
  host/join (w12-boot / w12-adapters seam); the new document defines the pass
  criteria for whoever runs it.
- Fleet aggregate `make poc test runtime` still exit 2 from stale
  kernel32_sync/files_adapter contract rows — owned by w12-adapters, not mine.
- Most valuable next: once w12-boot reaches menu host on port 4000, execute
  Step 3 of NET_PROTOCOL_ACCEPTANCE.md and evaluate Step 4 checks.
