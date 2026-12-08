#!/usr/bin/env python3
"""Passive Diablo II 1.14b stream/PCAP dissector. Python standard library only.

Protocol facts and verification: docs/reversing/MULTIPLAYER.md. This is original
parser code, not a port of game code. No shipped Huffman table or game bytes:
optionally read the table from the user's hash-checked private executable.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
PROFILE = json.loads((ROOT / "metadata/net/packet_sizes_114b.json").read_text())
SIZES = {d: {int(k, 16): v for k, v in t["packets"].items()}
         for d, t in PROFILE["tables"].items()}
LIMIT = 64 * 1024 * 1024
NAMES = {
    "cs": {0x01: "WalkToLocation", 0x03: "RunToLocation", 0x14: "OverheadChat",
           0x15: "Chat", 0x66: "WardenData", 0x67: "CreateGame", 0x68: "JoinGame",
           0x69: "LeaveGame", 0x6a: "EnterEnvironment", 0x6b: "Ready",
           0x6c: "SaveUpload", 0x6d: "KeepAlive", 0xff: "InternalControl"},
    "sc": {0x00: "GameLoading", 0x01: "GameFlags", 0x02: "LoadSuccess",
           0x03: "LoadAct", 0x04: "LoadComplete", 0x06: "GameExit",
           0x26: "Chat", 0x59: "CreatePlayer", 0x5b: "RosterPlayer",
           0x9c: "ItemAction", 0x9d: "OwnedItemAction", 0xae: "WardenData",
           0xaf: "CompressionNegotiation", 0xb0: "ConnectionAccepted",
           0xb2: "GameListEntry", 0xb3: "SaveChunk", 0xb4: "LogonResponse"},
}


class DecodeError(ValueError):
    """Malformed, incomplete, ambiguous or unsupported capture."""


def image_table(path: Path) -> bytes:
    """Read private 1.14b Huffman lengths; return bytes only in process memory."""
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != PROFILE["image_sha256"]:
        raise DecodeError("Game.exe hash differs from measured 1.14b profile")
    # Delayed import so synthetic/PCAP parsing has no PE dependency.
    sys.path.insert(0, str(ROOT / "tools/recomp"))
    from pe import PEImage
    pe = PEImage(data)
    offset = pe.rva_to_offset(0x707778 - pe.image_base)
    return data[offset:offset + 256]


class Huffman:
    """Descending-length canonical prefix decoder, MSB first, zero padding.

    Code assignment facts: libd2 util/huffman.zig (MIT), pinned in the memo.
    Tables are supplied privately or constructed synthetically by tests.
    """
    def __init__(self, lengths):
        if len(lengths) != 256 or any(type(n) is not int or not 1 <= n <= 15
                                      for n in lengths):
            raise DecodeError("Huffman table needs 256 lengths in 1..15")
        if sum(1 << (15 - n) for n in lengths) != 1 << 15:
            raise DecodeError("Huffman lengths do not form a complete prefix code")
        symbols = sorted(range(256), key=lambda s: (-lengths[s], s))
        self.lookup = {}
        code = 0
        previous = lengths[symbols[0]]
        for symbol in symbols:
            length = lengths[symbol]
            code >>= previous - length
            self.lookup[length, code] = symbol
            code += 1
            previous = length
        self.longest = max(lengths)

    def decode(self, data: bytes, limit: int = 65536) -> bytes:
        out = bytearray()
        code = length = 0
        for byte in data:
            for shift in range(7, -1, -1):
                code = (code << 1) | ((byte >> shift) & 1)
                length += 1
                symbol = self.lookup.get((length, code))
                if symbol is not None:
                    if len(out) >= limit:
                        raise DecodeError("decompressed frame exceeds limit")
                    out.append(symbol)
                    code = length = 0
                elif length >= self.longest:
                    raise DecodeError("invalid Huffman prefix")
        if length and (code != 0 or length > 7):
            raise DecodeError("nonzero or excessive Huffman padding")
        return bytes(out)


def _two_strings(data: bytes, start: int):
    first = data.find(b"\0", start)
    if first < 0:
        return None
    second = data.find(b"\0", first + 1)
    return None if second < 0 else second + 1


def packet_size(data: bytes, direction: str):
    """Return full size or None for incomplete; unknown opcodes never resync."""
    if not data:
        return None
    op = data[0]
    size = 16 if direction == "cs" and op == 0xff else SIZES[direction].get(op, 0)
    if size == 0:
        raise DecodeError(f"unknown {direction} opcode 0x{op:02x}")
    minimum = 1
    if size == -1:
        if direction == "cs":
            if op in (0x14, 0x15):
                end = _two_strings(data, 3)
                if end is None or len(data) <= end:
                    return None
                if data[end] > 127:
                    raise DecodeError("negative chat trailer length")
                size, minimum = end + 1 + data[end], 6
            elif op == 0x6c:
                if len(data) < 7:
                    return None
                size, minimum = 7 + data[1], 7
            elif op == 0x66:
                if len(data) < 3:
                    return None
                body = int.from_bytes(data[1:3], "little")
                if body > 0x1fd:
                    raise DecodeError("oversized opaque Warden envelope")
                size, minimum = body + 3, 3
        elif op == 0x26:
            size = _two_strings(data, 10)
            if size is None:
                return None
            minimum = 12
        elif op in (0x16, 0x5b, 0xa6, 0xae):
            offset = 2 if op == 0xa6 else 1
            minimum = {0x16: 13, 0x5b: 34, 0xa6: 4, 0xae: 3}[op]
            if len(data) < minimum:
                return None
            size = int.from_bytes(data[offset:offset + 2], "little")
            if op == 0xae:
                if size > 0x1fd:
                    raise DecodeError("oversized opaque Warden envelope")
                size += 3
        else:
            offset = {0x3e: 1, 0x94: 1, 0x9c: 2, 0x9d: 2,
                      0xa8: 6, 0xaa: 6, 0xac: 12, 0xaf: 1, 0xb3: 1}[op]
            # Minimum packet extent differs from the original routine's
            # receive-buffer lookahead (e.g. zero entries in a skill list).
            minimum = {0x94: 6, 0xb3: 7}.get(op, offset + 1)
            if len(data) <= offset:
                return None
            size = data[offset]
            if op == 0x94:
                size = (size + 2) * 3
            elif op == 0xaf:
                size = 2 if size == 0 else size + 1
            elif op == 0xb3:
                size += 7
    if size < minimum or size > 65536:
        raise DecodeError(f"invalid {direction} length {size} for 0x{op:02x}")
    return size if len(data) >= size else None


def describe(packet: bytes, direction: str, offset: int) -> dict:
    op = packet[0]
    event = {"kind": "packet", "direction": direction, "offset": offset,
             "opcode": f"0x{op:02x}", "name": NAMES[direction].get(op, "UnknownName"),
             "size": len(packet), "profile": "1.14b"}
    if direction == "cs" and op in (0x01, 0x03):
        event.update(x=int.from_bytes(packet[1:3], "little"),
                     y=int.from_bytes(packet[3:5], "little"))
    elif direction == "cs" and op == 0x68:
        event.update(character_class=packet[7],
                     game_version=int.from_bytes(packet[8:12], "little"),
                     locale=packet[20])
    elif direction == "sc" and op == 0xaf:
        event["compression_mode"] = packet[1]
    elif direction == "sc" and op == 0xb4:
        event["result"] = int.from_bytes(packet[1:5], "little")
    # Deliberately omit credentials, character names, chat, save and Warden bodies.
    return event


class Dissector:
    """Incremental ordered TCP payload parser; feed() boundaries are arbitrary."""
    def __init__(self, direction: str, mode: str = "auto", codec=None):
        if direction not in ("cs", "sc") or mode not in ("auto", "raw", "huffman"):
            raise ValueError("invalid direction or mode")
        self.direction = direction
        self.mode = "raw" if direction == "cs" else mode
        self.codec = codec
        self.buffer = bytearray()
        self.offset = 0
        self.inner = bytearray()
        self.inner_offset = 0

    def feed(self, data: bytes) -> list[dict]:
        if len(self.buffer) + len(data) > LIMIT:
            raise DecodeError("stream buffer exceeds limit")
        self.buffer.extend(data)
        events = []
        while self.buffer:
            if self.mode == "huffman":
                head = self.buffer[0]
                header = 2 if head >= 0xf0 else 1
                if len(self.buffer) < header:
                    break
                total = ((head & 15) << 8) | self.buffer[1] if header == 2 else head
                if total <= header or (header == 2 and total < 0xf0):
                    raise DecodeError(f"invalid compressed frame size {total}")
                if len(self.buffer) < total:
                    break
                event = {"kind": "frame", "direction": "sc", "offset": self.offset,
                         "size": total, "header_size": header, "decoded": self.codec is not None}
                events.append(event)
                if self.codec is not None:
                    self.inner.extend(self.codec.decode(bytes(self.buffer[header:total])))
                    while self.inner:
                        size = packet_size(self.inner, "sc")
                        if size is None:
                            break
                        item = describe(bytes(self.inner[:size]), "sc", self.inner_offset)
                        item["offset_space"] = "decompressed_stream"
                        item["completed_in_frame_at"] = self.offset
                        events.append(item)
                        del self.inner[:size]
                        self.inner_offset += size
                    if len(self.inner) > 65536:
                        raise DecodeError("unframed decompressed data exceeds limit")
            else:
                if self.mode == "auto" and self.buffer[0] != 0xaf:
                    raise DecodeError("S>C stream lacks 0xAF greeting; select explicit raw/huffman mode")
                total = packet_size(self.buffer, self.direction)
                if total is None:
                    break
                packet = bytes(self.buffer[:total])
                events.append(describe(packet, self.direction, self.offset))
                if self.mode == "auto":
                    if packet[1] not in (0, 1):
                        raise DecodeError("custom/unknown compression mode is unsupported")
                    self.mode = "huffman" if packet[1] else "raw"
            del self.buffer[:total]
            self.offset += total
        return events

    def finish(self):
        if self.buffer or self.inner:
            raise DecodeError(f"truncated stream: {len(self.buffer)} wire bytes and "
                              f"{len(self.inner)} decompressed bytes pending")
        if self.mode == "auto":
            raise DecodeError("empty S>C stream: no compression greeting")


def tcp_segments(capture: bytes, port: int = 4000):
    """Read classic PCAP Ethernet/VLAN, SLL/SLL2, raw IPv4 or loopback IPv4.

    TCP checksums are not verified (capture offload). IPv4 fragments are rejected.
    Unrelated frames are ignored. PCAPNG/IPv6 are explicitly unsupported.
    """
    magic = {b"\xd4\xc3\xb2\xa1": "<", b"\xa1\xb2\xc3\xd4": ">",
             b"\x4d\x3c\xb2\xa1": "<", b"\xa1\xb2\x3c\x4d": ">"}
    if len(capture) < 24 or bytes(capture[:4]) not in magic:
        raise DecodeError("expected classic PCAP (PCAPNG unsupported)")
    order = magic[bytes(capture[:4])]
    major, minor, _, _, snaplen, link = struct.unpack_from(order + "HHIIII", capture, 4)
    if (major, minor) != (2, 4) or link not in (0, 1, 12, 101, 108, 113, 228, 276):
        raise DecodeError(f"unsupported PCAP version/link type {major}.{minor}/{link}")
    pos = 24
    while pos < len(capture):
        if len(capture) - pos < 16:
            raise DecodeError("truncated PCAP record header")
        _, _, size, original = struct.unpack_from(order + "IIII", capture, pos)
        pos += 16
        if size > snaplen or size > original or size > len(capture) - pos:
            raise DecodeError("invalid/truncated PCAP record")
        if size != original:
            raise DecodeError("snaplen-truncated capture record")
        frame = capture[pos:pos + size]
        pos += size
        offset = 0
        protocol = 0x0800
        if link == 1:
            if len(frame) < 14:
                raise DecodeError("short Ethernet header")
            offset, protocol = 14, int.from_bytes(frame[12:14], "big")
            while protocol in (0x8100, 0x88a8):
                if len(frame) < offset + 4:
                    raise DecodeError("short VLAN header")
                protocol = int.from_bytes(frame[offset + 2:offset + 4], "big")
                offset += 4
        elif link in (113, 276):
            offset = 16 if link == 113 else 20
            if len(frame) < offset:
                raise DecodeError("short Linux cooked header")
            protocol = int.from_bytes(frame[14:16] if link == 113 else frame[:2], "big")
        elif link in (0, 108):
            if len(frame) < 4:
                raise DecodeError("short loopback header")
            family = int.from_bytes(frame[:4], "little" if order == "<" and link == 0 else "big")
            if family != 2:
                raise DecodeError("non-IPv4 loopback capture unsupported")
            offset = 4
        if protocol == 0x86dd:
            raise DecodeError("IPv6 capture unsupported")
        if protocol != 0x0800:
            continue
        ip = frame[offset:]
        if len(ip) < 20 or ip[0] >> 4 != 4:
            raise DecodeError("expected complete IPv4 header")
        ihl, total = (ip[0] & 15) * 4, int.from_bytes(ip[2:4], "big")
        if ihl < 20 or total < ihl or total > len(ip):
            raise DecodeError("invalid IPv4 lengths")
        if ip[9] != 6:
            continue
        if int.from_bytes(ip[6:8], "big") & 0x3fff:
            raise DecodeError("fragmented IPv4 TCP unsupported")
        tcp = ip[ihl:total]
        if len(tcp) < 20:
            raise DecodeError("short TCP header")
        src, dst, seq = struct.unpack_from("!HHI", tcp)
        if port not in (src, dst):
            continue
        if src == dst == port:
            raise DecodeError("ambiguous TCP direction: both ports equal server port")
        hlen = (tcp[12] >> 4) * 4
        if hlen < 20 or hlen > len(tcp):
            raise DecodeError("invalid TCP data offset")
        a = (".".join(map(str, ip[12:16])), src)
        b = (".".join(map(str, ip[16:20])), dst)
        yield (a, b), "sc" if src == port else "cs", seq, tcp[13], tcp[hlen:]


def reassemble(capture: bytes, port: int = 4000):
    """Offline reordering/retransmission handling; refuse gaps/conflicting overlaps.

    A four-tuple reused with a different SYN is rejected; split such captures first.
    Sequence arithmetic permits one wrap for streams smaller than LIMIT (<2**31).
    """
    flows = {}
    for key, direction, seq, flags, payload in tcp_segments(capture, port):
        flow = flows.setdefault(key, {"direction": direction, "syn": None, "parts": []})
        if flags & 2:
            if flow["syn"] is not None and flow["syn"] != seq:
                raise DecodeError("reused TCP four-tuple; split sessions before dissection")
            flow["syn"] = seq
            seq = (seq + 1) & 0xffffffff
        if payload:
            flow["parts"].append((seq, payload))
    for key, flow in flows.items():
        parts = flow["parts"]
        if not parts:
            continue
        anchor = (flow["syn"] + 1) & 0xffffffff if flow["syn"] is not None else parts[0][0]
        positioned = [(((seq - anchor + (1 << 31)) & 0xffffffff) - (1 << 31), data)
                      for seq, data in parts]
        positioned.sort(key=lambda pair: pair[0])
        start = 0 if flow["syn"] is not None else positioned[0][0]
        result = bytearray()
        for offset, data in positioned:
            offset -= start
            if offset < 0:
                raise DecodeError("TCP data precedes SYN")
            if offset > len(result):
                raise DecodeError(f"TCP capture gap of {offset - len(result)} bytes")
            overlap = min(len(result) - offset, len(data))
            if result[offset:offset + overlap] != data[:overlap]:
                raise DecodeError("conflicting TCP retransmission")
            if len(result) + len(data) - overlap > LIMIT:
                raise DecodeError("TCP stream exceeds limit")
            result.extend(data[overlap:])
        yield key, flow["direction"], bytes(result), flow["syn"] is not None


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("--format", choices=("stream", "pcap"), default="stream")
    parser.add_argument("--direction", choices=("cs", "sc"))
    parser.add_argument("--sc-mode", choices=("auto", "raw", "huffman"), default="auto")
    parser.add_argument("--port", type=int, default=4000)
    tables = parser.add_mutually_exclusive_group()
    tables.add_argument("--game-exe", type=Path)
    tables.add_argument("--code-lengths", type=Path, help="private/synthetic JSON list of 256 lengths")
    args = parser.parse_args(argv)
    if args.format == "stream" and not args.direction:
        parser.error("--direction is required for a raw stream")
    if not 1 <= args.port <= 65535:
        parser.error("--port must be in 1..65535")
    try:
        with args.capture.open("rb") as file:
            capture = file.read(LIMIT + 1)
        if len(capture) > LIMIT:
            raise DecodeError("input exceeds 64 MiB; split the capture")
        lengths = image_table(args.game_exe) if args.game_exe else (
            json.loads(args.code_lengths.read_text()) if args.code_lengths else None)
        codec = Huffman(list(lengths)) if lengths is not None else None
        flows = reassemble(capture, args.port) if args.format == "pcap" else [
            (None, args.direction, capture, None)]
        count = 0
        for key, direction, payload, syn_seen in flows:
            if args.format == "pcap" and args.direction and direction != args.direction:
                continue
            count += 1
            decoder = Dissector(direction, args.sc_mode, codec)
            for offset in range(0, len(payload), 4096):
                for event in decoder.feed(payload[offset:offset + 4096]):
                    if key is not None:
                        event.update(flow=key, syn_seen=syn_seen)
                    print(json.dumps(event, sort_keys=True))
            decoder.finish()
        if not count:
            raise DecodeError("no matching TCP payload streams")
    except (OSError, ValueError, TypeError) as error:
        print(f"dissect: {error}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
