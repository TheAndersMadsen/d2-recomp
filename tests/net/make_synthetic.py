#!/usr/bin/env python3
"""Write an invented offline capture, with a synthetic (not game) Huffman table."""
import argparse
import json
from pathlib import Path

from test_dissect import frame, ip_tcp, packet, pcap


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    join = bytearray(packet(0x68, 37))
    join[7] = 2
    join[8:12] = (14).to_bytes(4, "little")
    join[21:27] = b"Tester"
    cs = bytes(join) + b"\x6b\x03\x10\x00\x20\x00" + packet(0x6d, 13)
    sc = b"\xaf\x01" + frame(b"\x02" + packet(0x01, 8))
    # Packet fragmentation, reordering and retransmission are intentional.
    segments = [ip_tcp(b"", 99, flags=2),
                ip_tcp(b"", 899, src=4000, dst=23456, flags=0x12),
                ip_tcp(cs[20:], 120), ip_tcp(cs[:20], 100), ip_tcp(cs[:10], 100),
                ip_tcp(sc[:1], 900, src=4000, dst=23456),
                ip_tcp(sc[1:], 901, src=4000, dst=23456)]
    (args.out / "synthetic.pcap").write_bytes(pcap(segments))
    (args.out / "synthetic.cs").write_bytes(cs)
    (args.out / "synthetic.sc").write_bytes(sc)
    (args.out / "synthetic-lengths.json").write_text(json.dumps([8] * 256) + "\n")
    print("Synthetic only: 4 C>S packets, 1 S>C greeting, 1 frame, 2 decoded S>C packets")


if __name__ == "__main__":
    main()
