"""Entirely synthetic packets and PCAPs: no captures or game tables shipped."""
import contextlib
import importlib.util
import io
import json
from pathlib import Path
import struct
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("dissect", ROOT / "tools/net/dissect.py")
net = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(net)


def packet(op, size):
    return bytes([op]) + bytes(size - 1)


def frame(payload):
    size = len(payload) + 1
    if size < 240:
        return bytes([size]) + payload
    size += 1
    return bytes([240 | (size >> 8), size & 255]) + payload


def ip_tcp(payload, seq=100, src=23456, dst=4000, flags=0x18):
    tcp = struct.pack("!HHIIBBHHH", src, dst, seq, 0, 0x50, flags, 4096, 0, 0) + payload
    addresses = (b"\x7f\x00\x00\x01", b"\x7f\x00\x00\x02")
    if src == 4000:
        addresses = addresses[::-1]
    ip = struct.pack("!BBHHHBBH4s4s", 0x45, 0, 20 + len(tcp), 1, 0,
                     64, 6, 0, *addresses)
    return ip + tcp


def pcap(frames, link=1, order="<", nano=False):
    out = struct.pack(order + "IHHIIII", 0xa1b23c4d if nano else 0xa1b2c3d4,
                      2, 4, 0, 0, 65535, link)
    for ip in frames:
        if link == 1:
            wire = bytes(12) + b"\x08\x00" + ip
        elif link == 113:
            wire = bytes(14) + b"\x08\x00" + ip
        elif link == 276:
            wire = b"\x08\x00" + bytes(18) + ip
        elif link in (0, 108):
            wire = struct.pack(order + "I" if link == 0 else "!I", 2) + ip
        else:
            wire = ip
        out += struct.pack(order + "IIII", 1, 0, len(wire), len(wire)) + wire
    return out


class PacketTests(unittest.TestCase):
    def parse(self, data, direction="cs", mode="auto", codec=None, step=1):
        decoder = net.Dissector(direction, mode, codec)
        events = []
        for i in range(0, len(data), step):
            events.extend(decoder.feed(data[i:i + step]))
        decoder.finish()
        return events

    def test_join_movement_keepalive(self):
        join = bytearray(packet(0x68, 37))
        join[7] = 2
        join[8:12] = (14).to_bytes(4, "little")
        events = self.parse(bytes(join) + b"\x03\x34\x12\x78\x56" + packet(0x6d, 13))
        self.assertEqual([x["size"] for x in events], [37, 5, 13])
        self.assertEqual(events[0]["game_version"], 14)
        self.assertEqual(events[1]["x"], 0x1234)
        self.assertEqual(events[1]["y"], 0x5678)

    def test_every_fixed_size_and_every_split(self):
        for direction, table in net.SIZES.items():
            for op, size in table.items():
                if size <= 0:
                    continue
                data = packet(op, size)
                for split in range(size + 1):
                    with self.subTest(direction=direction, op=op, split=split):
                        decoder = net.Dissector(direction, "raw")
                        events = decoder.feed(data[:split]) + decoder.feed(data[split:])
                        decoder.finish()
                        self.assertEqual(len(events), 1)
                        self.assertEqual(events[0]["size"], size)

    def test_chat_measured_header_and_trailer(self):
        data = b"\x15\x01\x00hello\0recipient\0\x02XY\x6b"
        events = self.parse(data)
        self.assertEqual([e["opcode"] for e in events], ["0x15", "0x6b"])
        self.assertNotIn("hello", json.dumps(events))
        with self.assertRaisesRegex(net.DecodeError, "negative"):
            self.parse(b"\x15\0\0x\0y\0\xff")

    def test_save_upload_length_is_u8_not_u16(self):
        data = b"\x6c\x02\x80\0\0\0\0AB\x6b"
        events = self.parse(data)
        self.assertEqual([e["size"] for e in events], [9, 1])

    def test_variable_sc_rules(self):
        examples = [
            b"\x16\x0d\0" + bytes(10), b"\x5b\x22\0" + bytes(31),
            b"\x3e\x02", b"\x94\x01" + bytes(7),
            b"\x9c\0\x03", b"\x9d\0\x03", b"\xa6\0\x04\0",
            b"\xa8" + bytes(5) + b"\x07", b"\xaa" + bytes(5) + b"\x07",
            b"\xac" + bytes(11) + b"\x0d", b"\xae\x02\0AB",
            b"\xaf\0", b"\xaf\x01", b"\xb3\x01" + bytes(6),
            b"\x26" + bytes(9) + b"tester\0message\0",
        ]
        for data in examples:
            with self.subTest(op=data[0]):
                self.assertEqual(self.parse(data, "sc", "raw")[0]["size"], len(data))

    def test_invalid_variable_lengths(self):
        for data in (b"\x9c\0\0", b"\x3e\x01", b"\xa6\0\x01\0",
                     b"\xae\xfe\x01", b"\xb3\0" + bytes(4)):
            with self.subTest(data=data):
                with self.assertRaises(net.DecodeError):
                    self.parse(data, "sc", "raw")

    def test_zero_count_packets_need_no_following_packet_lookahead(self):
        for data in (b"\x94\0" + bytes(4), b"\xb3\0" + bytes(5)):
            events = self.parse(data + b"\xb0", "sc", "raw")
            self.assertEqual([e["size"] for e in events], [len(data), 1])

    def test_opaque_envelopes_only(self):
        events = self.parse(b"\x66\x02\0AB\x6b")
        self.assertEqual([e["size"] for e in events], [5, 1])
        with self.assertRaises(net.DecodeError):
            self.parse(b"\x66\xfe\x01")

    def test_raw_negotiation_and_coalesced_packets(self):
        events = self.parse(b"\xaf\0\0\x02\xb0", "sc")
        self.assertEqual([e["opcode"] for e in events], ["0xaf", "0x00", "0x02", "0xb0"])

    def test_compressed_negotiation_without_table(self):
        events = self.parse(b"\xaf\x01" + frame(b"abc") + frame(b"x" * 238), "sc")
        self.assertEqual([e["size"] for e in events], [2, 4, 239])
        self.assertFalse(events[1]["decoded"])

    def test_extended_frame_boundary(self):
        for size in (237, 238, 239, 240, 4093):
            wire = frame(b"x" * size)
            events = self.parse(wire, "sc", "huffman", step=13)
            self.assertEqual(events[0]["size"], len(wire))
            self.assertEqual(events[0]["header_size"], 1 if size < 239 else 2)

    def test_invalid_and_truncated_frames(self):
        for wire in (b"\0", b"\x01", b"\xf0\x02", b"\xf0", b"\x03X"):
            with self.subTest(wire=wire), self.assertRaises(net.DecodeError):
                self.parse(wire, "sc", "huffman")

    def test_custom_greeting_is_explicitly_unsupported(self):
        with self.assertRaisesRegex(net.DecodeError, "custom"):
            self.parse(b"\xaf\x81" + bytes(128), "sc")

    def test_truncated_packet_and_unknown_opcode(self):
        with self.assertRaisesRegex(net.DecodeError, "truncated"):
            self.parse(b"\x68\0\0")
        with self.assertRaisesRegex(net.DecodeError, "unknown"):
            self.parse(b"\xfe\x01")
        with self.assertRaisesRegex(net.DecodeError, "greeting"):
            self.parse(b"\xb0", "sc")

    def test_synthetic_huffman_identity_and_bounded_output(self):
        codec = net.Huffman([8] * 256)
        self.assertEqual(codec.decode(bytes(range(256))), bytes(range(256)))
        with self.assertRaisesRegex(net.DecodeError, "exceeds"):
            codec.decode(b"abc", limit=2)

    def test_huffman_padding_independent_vector(self):
        # Complete synthetic tree: 0 -> 1; 255 -> 01111111;
        # symbols 1..254 -> nine-bit values 0..253. No game table involved.
        codec = net.Huffman([1] + [9] * 254 + [8])
        self.assertEqual(codec.decode(b"\xe0"), bytes(3))
        self.assertEqual(codec.decode(b"\x00\x00"), b"\x01")
        self.assertEqual(codec.decode(b"\x7f"), b"\xff")
        with self.assertRaisesRegex(net.DecodeError, "padding"):
            codec.decode(b"\x01")

    def test_invalid_huffman_tables(self):
        for lengths in ([], [0] * 256, [1] * 256, [9] * 256, [True] * 256):
            with self.assertRaises(net.DecodeError):
                net.Huffman(lengths)

    def test_packet_split_across_compressed_frames(self):
        codec = net.Huffman([8] * 256)
        data = b"\xaf\x01" + frame(b"\x01\0") + frame(bytes(6) + b"\xb0")
        events = self.parse(data, "sc", codec=codec)
        packets = [e for e in events if e["kind"] == "packet"]
        self.assertEqual([e["size"] for e in packets], [2, 8, 1])
        self.assertEqual(packets[1]["offset_space"], "decompressed_stream")
        with self.assertRaisesRegex(net.DecodeError, "decompressed bytes"):
            self.parse(b"\xaf\x01" + frame(b"\x01\0"), "sc", codec=codec)


class CaptureTests(unittest.TestCase):
    def test_all_linktypes_endian_resolutions(self):
        for link in (0, 1, 12, 101, 108, 113, 228, 276):
            for order in ("<", ">"):
                for nano in (False, True):
                    with self.subTest(link=link, order=order, nano=nano):
                        flows = list(net.reassemble(pcap([ip_tcp(b"\x6b")], link, order, nano)))
                        self.assertEqual(flows[0][1:3], ("cs", b"\x6b"))

    def test_reordering_retransmission_and_syn(self):
        frames = [ip_tcp(b"", 99, flags=2), ip_tcp(b"cde", 102),
                  ip_tcp(b"abc", 100), ip_tcp(b"bcde", 101)]
        flows = list(net.reassemble(pcap(frames)))
        self.assertEqual(flows[0][2:], (b"abcde", True))

    def test_out_of_order_without_syn(self):
        flows = list(net.reassemble(pcap([ip_tcp(b"cde", 102), ip_tcp(b"ab", 100)])))
        self.assertEqual(flows[0][2:], (b"abcde", False))

    def test_sequence_wrap(self):
        flows = list(net.reassemble(pcap([ip_tcp(b"ab", 0xfffffffe), ip_tcp(b"cd", 0)])))
        self.assertEqual(flows[0][2], b"abcd")

    def test_gap_and_conflicting_overlap(self):
        for frames in ([ip_tcp(b"a", 100), ip_tcp(b"c", 102)],
                       [ip_tcp(b"ab", 100), ip_tcp(b"z", 101)]):
            with self.assertRaises(net.DecodeError):
                list(net.reassemble(pcap(frames)))

    def test_reused_four_tuple(self):
        with self.assertRaisesRegex(net.DecodeError, "reused"):
            list(net.reassemble(pcap([ip_tcp(b"", 10, flags=2), ip_tcp(b"", 20, flags=2)])))

    def test_two_directions(self):
        flows = list(net.reassemble(pcap([ip_tcp(b"\x6b"), ip_tcp(b"\xaf\0", src=4000, dst=23456)])))
        self.assertEqual([f[1] for f in flows], ["cs", "sc"])

    def test_no_matching_flow(self):
        self.assertEqual(list(net.reassemble(pcap([ip_tcp(b"x", dst=9999)]))), [])

    def test_truncated_records(self):
        data = pcap([ip_tcp(b"x")])
        for truncated in (data[:10], data[:30], data[:-1]):
            with self.assertRaises(net.DecodeError):
                list(net.reassemble(truncated))
        changed = bytearray(data)
        struct.pack_into("<I", changed, 36, len(data))
        with self.assertRaisesRegex(net.DecodeError, "snaplen"):
            list(net.reassemble(changed))

    def test_fragmented_ipv4_and_short_tcp(self):
        fragmented = bytearray(ip_tcp(b"x"))
        fragmented[6] = 0x20
        with self.assertRaisesRegex(net.DecodeError, "fragmented"):
            list(net.reassemble(pcap([fragmented])))
        malformed = bytearray(ip_tcp(b"x"))
        malformed[32] = 0xf0
        with self.assertRaisesRegex(net.DecodeError, "TCP data offset"):
            list(net.reassemble(pcap([malformed])))

    def test_vlan(self):
        data = bytearray(pcap([ip_tcp(b"\x6b")]))
        data[52:54] = b"\x81\0\0\x01\x08\0"
        for offset in (32, 36):
            struct.pack_into("<I", data, offset, struct.unpack_from("<I", data, offset)[0] + 4)
        self.assertEqual(list(net.reassemble(data))[0][2], b"\x6b")


class CLITests(unittest.TestCase):
    def run_cli(self, data, *args):
        with tempfile.TemporaryDirectory(prefix="net-protocol-") as directory:
            path = Path(directory) / "synthetic.bin"
            path.write_bytes(data)
            stdout, stderr = io.StringIO(), io.StringIO()
            with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
                status = net.main([str(path), *args])
            return status, stdout.getvalue(), stderr.getvalue()

    def test_stream_json(self):
        status, out, err = self.run_cli(b"\x6b", "--direction", "cs")
        self.assertEqual((status, err), (0, ""))
        self.assertEqual(json.loads(out)["opcode"], "0x6b")

    def test_pcap_cli(self):
        status, out, err = self.run_cli(pcap([ip_tcp(b"\x6b")]), "--format", "pcap")
        self.assertEqual((status, err), (0, ""))
        self.assertFalse(json.loads(out)["syn_seen"])

    def test_empty_and_malformed_fail(self):
        status, _, err = self.run_cli(b"\xff", "--format", "pcap")
        self.assertEqual(status, 2)
        self.assertIn("classic PCAP", err)
        status, _, err = self.run_cli(pcap([]), "--format", "pcap")
        self.assertEqual(status, 2)
        self.assertIn("no matching", err)


if __name__ == "__main__":
    unittest.main()
