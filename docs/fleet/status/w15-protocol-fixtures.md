# w15-protocol-fixtures — wave 15 (2026-10-07)

State: mission complete. Verified passive protocol fixture generation and
dissection hashes against the current frozen parser — zero drift from the
w12-protocol-tests predecessor — recorded everything in the new
`docs/fleet/PROTOCOL_FIXTURE_MANIFEST.md`, and added the missing
reproducibility regression (3 new tests; suite 32 → 35, all green). All
evidence is **synthetic fixture only**; no game Host/Join claim exists or is
made. No game, probe, compiler, or network was run. No git writes.

## Last verified results

`nice -n 10 make test-net` (log: build/w15-protocol-fixtures/run1/test-net.log):

```text
Ran 35 tests in 0.308s
OK
```

(32 inherited parser tests unchanged + 3 new fixture-repro regression tests.)

Fixture reproducibility — `tests/net/make_synthetic.py` twice into unique
dirs run1/repro/{a,b}: all four files byte-identical, hashes equal to the
predecessor's w12 records: synthetic.pcap `b8a202b4…`, synthetic.cs
`bbf6c30a…`, synthetic.sc `b8c00c6e…`, synthetic-lengths.json `34677836…`.

Dissection with frozen parser: exit 0, 8 records, byte-identical JSONL across
both generations and equal to predecessor (`777fbd22…`); structure 4 C>S
(0x68/37 incl. game_version 14, 0x6b/1, 0x03/5, 0x6d/13), 0xAF/2 greeting,
frame/10 decoded, 0x02/1 + 0x01/8 S>C.

`nice -n 10 python3 tools/net/verify_image.py priv/game/1.14b/PC/Game.exe
--compare-114d priv/game/1.14d/Game.exe` (log: run1/image-facts.log): PASS;
1.14b SHA256 `0680e266…`, 1.14d `631066c1…`; 113 C>S / 181 S>C sizes,
canonical Huffman tree, handler tables 174/175 and 91/103 — all identical to
predecessor records, no drift.

`python3 tools/repo_guard.py tree`:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Frozen source snapshots hashed (dissect.py `b31dc6af…`,
verify_image.py `af26a158…`, make_synthetic.py `c729151a…`,
test_dissect.py `4657ee39…`, packet_sizes_114b.json `a6c301bb…`,
functions_114b.json `a0b4f36a…`) — full table in the manifest.

## New deliverable

- `tests/net/test_fixture_repro.py` — reproducibility regression: two
  independent generations byte-identical; fixture files and dissection JSONL
  pinned against `tests/net/fixture_manifest.json`; failure messages direct
  re-pinning to this agent. Pins intentionally fail on drift of
  make_synthetic.py / parser / metadata.
- `docs/fleet/PROTOCOL_FIXTURE_MANIFEST.md` — synthetic-vs-game scope
  statement, frozen input hashes, fixture + dissection + static image fact
  hashes, drift statement (none vs w12), reproduce commands, provenance.

## READY TO COMMIT

- docs/fleet/PROTOCOL_FIXTURE_MANIFEST.md (new)
- tests/net/fixture_manifest.json (new)
- tests/net/test_fixture_repro.py (new)
- docs/fleet/status/w15-protocol-fixtures.md
- docs/fleet/outbox/w15-protocol-fixtures.md
- tests/net/test_dissect.py, tests/net/make_synthetic.py (inherited wave-10
  files, untracked in git, unchanged this wave, green — include so the suite
  actually runs from a fresh clone)

Verify commands:

```sh
nice -n 10 make test-net
python3 tests/net/make_synthetic.py /tmp/pf-check && rm -rf /tmp/pf-check
python3 tools/repo_guard.py tree
```

(build/w15-protocol-fixtures/** is private/ignored evidence. tools/net/**,
NET_PROTOCOL_ACCEPTANCE.md and the Makefile were read, not modified.)

## Blockers / next

- No blockers for my files. Actual Host/Join evidence still does not exist;
  it remains with w15-network's acceptance procedure and w15-world's sole
  boot authority.
- Next: when a real loopback capture run happens, execute Step 1's fixture
  gate (now automated by my regression) and record run-specific event hashes
  as a private artifact, not here.
