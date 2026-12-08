#!/usr/bin/env python3
"""w95: synthetic game folders whose archives hold the CD-key names.

Builds, with tools/mpq.py's writer (no game bytes involved):
  <out>/with-keys/d2sfx.mpq     holds data\\global\\sfx\\cursor\\wavindx.wav
  <out>/with-keys/d2char.mpq    holds data\\global\\chars\\am\\cof\\amblxbow.cof
  <out>/classic-only/d2sfx.mpq  holds the classic name only
  <out>/no-keys/d2sfx.mpq, d2char.mpq   hold other names only
  <out>/not-an-archive/d2sfx.mpq        plain text

Used by tests/w95/network_policy_test.c to check that the host's key check
looks inside the archives where the retail installer keeps the keys.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import mpq  # noqa: E402

CLASSIC = "data\\global\\sfx\\cursor\\wavindx.wav"
EXPANSION = "data\\global\\chars\\am\\cof\\amblxbow.cof"


def archive(out: Path, name: str, members) -> None:
    out.mkdir(parents=True, exist_ok=True)
    (out / name).write_bytes(mpq.build_mpq(list(members), header_at=0))


def main(argv=None) -> int:
    argv = sys.argv[1:] if argv is None else argv
    if len(argv) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    out = Path(argv[0])
    archive(out / "with-keys", "d2sfx.mpq", [(CLASSIC, b"k" * 72), ("data\\global\\sound.wav", b"w")])
    archive(out / "with-keys", "d2char.mpq", [(EXPANSION, b"K" * 72)])
    archive(out / "classic-only", "d2sfx.mpq", [(CLASSIC, b"k" * 72)])
    archive(out / "classic-only", "d2char.mpq", [("data\\global\\chars\\am\\cof\\amblxbow2.cof", b"x")])
    archive(out / "no-keys", "d2sfx.mpq", [(r"data\global\sfx\cursor\curindx.wav", b"owner")])
    archive(out / "no-keys", "d2char.mpq", [("data\\global\\chars\\am\\cof\\amblxwalk.cof", b"x")])
    (out / "not-an-archive").mkdir(parents=True, exist_ok=True)
    (out / "not-an-archive" / "d2sfx.mpq").write_bytes(b"this is not an archive\n")
    print(f"mpq_fixture: written under {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
