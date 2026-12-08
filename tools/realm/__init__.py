"""tools/realm — d2o-shaped realm protocol, framing layer (slice 2).

Clean-room implementation of the realm-protocol ADOPTION spec
(docs/fleet/REALM_PROTOCOL_ADOPTION.md), from the protocol map documented in
docs/fleet/RESEARCH_BROWSER_D2_BUNDLES.md §1.6–§1.8. Per repo policy
(docs/LEGAL.md) and the research doc itself: NO code or data is imported from
d2o/diablo.red/D2MOO/D2 Survivors — this package is written from the
protocol spec text only.

Slice 2 contents (see docs/realm/SLICE2.md; slice 1 in SLICE1.md):

  datahash     — FNV-1a-32 dataHash (the hello version/dataHash gate)
  dataprofile  — the dataHash POLICY over the compiled corpus + the frozen
                 hello.data dataProfile + the frozen client identity
  framing      — length-prefixed text/binary frame carrier (our WS shim)
  snapshot     — the byte-pinned 0x53 world-snapshot codec (7 + 16N bytes)
  messages     — the {t: opcode} envelope registry for every pinned message
  session      — client state machine: connect -> auth -> realm -> game join
  d2s_meta     — .d2s blob metadata (chars are blobs, not JSON — ADOPTION §6)
  tickets      — real ticket grants: 32-hex tokens, single-use, TTL, fresh-
                 per-join refetch (the §9 Q2 decisions)
  wire         — the framing layer over loopback TCP + the wave-80-style
                 JSONL traffic log
  loopback     — in-memory server harness speaking both sides (blob chars,
                 real tickets, game welcome cls from the blob)
  hosting      — the realm as a HOSTING process: the cross-process ticket
                 lane (realm ↔ gameserver channel) + the wired hello gate

Transport truth (BUNDLES §1.7): the d2o realm protocol rides WebSocket with
JSON text frames for control and binary frames for world state; TLS is the
only crypto layer — there are NO message MACs/checksums on the wire. The one
checksum-shaped value in the spec is the dataHash (FNV-1a-32, 8 hex chars);
the .d2s checksum is the save format's own rotate-left sum, never a wire
checksum.
"""

from __future__ import annotations

from .messages import PROTOCOL_VERSION  # re-export: §1.7.1 protocol constant

__all__ = ["PROTOCOL_VERSION"]
