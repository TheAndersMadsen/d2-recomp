#!/usr/bin/env python3
"""read_log.py — read a Battle.net traffic log and state how far the logon got.

Works on the Winsock lane's JSON-lines traffic log from either host (the
boot probe's `--winsock-log`, or d2r-playhost's `--net-log`). Reuses the
passive decoders of tools/bnet/run_bnet.py; decodes, sends nothing.

    python3 tools/bnet/read_log.py LOG.jsonl [--json]

The verdict names the milestones of a classic Battle.net logon, each with
the evidence from the log:
  connected          the game opened the BNCS connection (TCP 6112)
  auth_info_sent     the game sent SID_AUTH_INFO (0x50)
  auth_info_reply    the server answered SID_AUTH_INFO (0x50): file + equation
  auth_check_sent    the game sent SID_AUTH_CHECK (0x51): the version hash and
                     the key records — this is where the version check and the
                     installed keys show
  auth_check_result  the server's answer to SID_AUTH_CHECK (0x51); 0x0 = the
                     version and the keys are accepted
  account_logon      the game sent SID_AUTH_ACCOUNTLOGON (0x53) — it only can
                     once the account logon screen was shown and filled in
  logged_on          the server accepted the logon proof (0x54, result 0x0)
Stdlib only.
"""
import argparse
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import run_bnet  # noqa: E402  (the passive decoders; importing runs nothing)

# BNETDocs names (https://bnetdocs.org/packet/index), for the milestones.
NAMES = {
    0x50: "SID_AUTH_INFO", 0x51: "SID_AUTH_CHECK", 0x52: "SID_AUTH_ACCOUNTCREATE",
    0x53: "SID_AUTH_ACCOUNTLOGON", 0x54: "SID_AUTH_ACCOUNTLOGONPROOF",
    0x55: "SID_AUTH_ACCOUNTCHANGE", 0x56: "SID_AUTH_ACCOUNTCHANGEPROOF",
    0x57: "SID_AUTH_ACCOUNTUPGRADE", 0x58: "SID_AUTH_ACCOUNTUPGRADEPROOF",
    0x59: "SID_SETEMAIL", 0x25: "SID_PING", 0x0A: "SID_ENTERCHAT",
    0x0B: "SID_GETCHANNELLIST", 0x0C: "SID_JOINCHANNEL", 0x0F: "SID_CHATEVENT",
    0x0E: "SID_CHATCOMMAND", 0x05: "SID_NETGAMEPORT", 0x33: "SID_GETFILETIME",
    0x3A: "SID_LOGONRESPONSE2", 0x3E: "SID_LOGONREALMEX", 0x40: "SID_QUERYREALMS2",
    0x45: "SID_REALMLOGIN", 0x46: "SID_NEWS_INFO", 0x49: "SID_FILETIME",
}


def packets(sock_conns: dict) -> list:
    """Every BNCS packet of every connection, in time order: which connection,
    which direction, when (the event's own clock), and the decoded fields."""
    out = []
    for sock, c in sock_conns.items():
        if b"\xff\x50" not in bytes(c["cs"])[:64]:
            continue  # not the BNCS connection (the download connection speaks BNFTP)
        first = {"cs": True, "sc": False}
        for e in c["events"]:
            api = e["api"]
            data = bytes.fromhex(e.get("hex", ""))
            if api not in ("send", "recv") or e.get("peek"):
                continue
            direction = "cs" if api == "send" else "sc"
            for rec in run_bnet.decode_bncs(direction, data, first[direction]):
                first[direction] = False
                pid = int(rec["id"], 16) if "id" in rec else None
                rec.update(t=e["t"], sock=sock, direction=direction)
                if pid is not None:
                    rec["name"] = NAMES.get(pid, run_bnet.BNCS.get(pid, rec.get("name", "?")))
                out.append(rec)
    out.sort(key=lambda r: r["t"])
    return out


def verdict(pk: list, conns: dict) -> dict:
    v = {k: None for k in ("connected", "auth_info_sent", "auth_info_reply",
                           "auth_check_sent", "auth_check_result",
                           "account_logon", "logged_on", "realm_logon")}
    v["connections"] = [
        {k: c.get(k) for k in ("sock", "local", "peer")} | {"bytes_to_server": len(c["cs"]),
                                                             "bytes_from_server": len(c["sc"])}
        for c in conns.values()]
    v["connected"] = any(":6112" in (c.get("peer") or "") for c in conns.values())
    for r in pk:
        pid = int(r["id"], 16) if "id" in r else None
        f = r.get("fields") or {}
        if pid == 0x50 and r["direction"] == "cs" and v["auth_info_sent"] is None:
            v["auth_info_sent"] = {"t": r["t"], **f}
        elif pid == 0x50 and r["direction"] == "sc" and v["auth_info_reply"] is None:
            v["auth_info_reply"] = {"t": r["t"], **f}
        elif pid == 0x51 and r["direction"] == "cs" and v["auth_check_sent"] is None:
            keys = f.get("key_records") or []
            v["auth_check_sent"] = {
                "t": r["t"], "client_token": f.get("client_token"),
                "exe_version": f.get("exe_version"), "exe_hash": f.get("exe_hash"),
                "keys": f.get("keys"),
                "key_lengths": [k.get("len") for k in keys],
                "key_products": [k.get("product") for k in keys],
                "exe_info": f.get("exe_info"), "key_owner": f.get("key_owner")}
        elif pid == 0x51 and r["direction"] == "sc" and v["auth_check_result"] is None:
            v["auth_check_result"] = {"t": r["t"], "code": f.get("result"),
                                      "meaning": f.get("meaning"), "info": f.get("info")}
        elif pid in (0x3A, 0x53) and r["direction"] == "cs" and v["account_logon"] is None:
            v["account_logon"] = {"t": r["t"]}
        elif pid in (0x3A, 0x54) and r["direction"] == "sc" and v["logged_on"] is None:
            code = struct.unpack_from("<I", bytes.fromhex(r["hex"]), 0)[0] if len(r["hex"]) >= 8 else None
            v["logged_on"] = {"t": r["t"], "result": hex(code) if code is not None else None,
                              "ok": code == 0}
        elif pid == 0x3E and r["direction"] == "sc" and v["realm_logon"] is None:
            v["realm_logon"] = {"t": r["t"]}
    return v


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("log", type=Path)
    ap.add_argument("--json", action="store_true", help="the verdict as JSON only")
    ap.add_argument("--quiet", action="store_true", help="no per-packet timeline")
    a = ap.parse_args(argv)
    if not a.log.is_file():
        print(f"read_log: no such log: {a.log}", file=sys.stderr)
        return 2
    events = run_bnet.load_events(a.log)
    conns = run_bnet.connections(events)
    pk = packets(conns)
    v = verdict(pk, conns)
    if a.json:
        print(json.dumps(v, indent=1))
    else:
        if not a.quiet:
            print(f"# {a.log}: {len(events)} events, {len(conns)} connection(s), {len(pk)} BNCS packets")
            t0 = events[0]["t"]
            for r in pk:
                where = "game > Blizzard" if r["direction"] == "cs" else "Blizzard > game"
                extra = run_bnet.compact(r.get("fields") or {}) if r.get("fields") else ""
                if "error" in r:
                    print(f"{r['t'] - t0:9.3f}  {where:14}  {r['error']}")
                    continue
                label = r.get("name") or r.get("kind") or "?"
                print(f"{r['t'] - t0:9.3f}  {where:14}  {label}"
                      f"  len={r.get('len', '')}  {extra}")
        print()
        def say(label, value, describe, none_text):
            print(f"{'YES' if value else 'no ':>3}  {label:17} {describe(value) if value else none_text}")

        say("connected", v["connected"], lambda x: "the game connected to a Battle.net gateway on 6112",
            "no connection to port 6112")
        say("auth_info_sent", v["auth_info_sent"], lambda r: f"at {r['t']:.3f}", "")
        say("auth_info_reply", v["auth_info_reply"],
            lambda r: f"file {r.get('mpq_filename')!r}, equation {r.get('value_string')!r}", "")

        def describe_check(c):
            return (f"exe info {c.get('exe_info')!r}; {c.get('keys')} key record(s), lengths "
                    f"{c.get('key_lengths')}, products {c.get('key_products')}; "
                    f"owner {c.get('key_owner')!r}")
        say("auth_check_sent", v["auth_check_sent"], describe_check, "SID_AUTH_CHECK was never sent")
        say("auth_check_result", v["auth_check_result"],
            lambda r: f"code {r.get('code')} = {r.get('meaning')}; info {r.get('info')!r}",
            "the server never answered the key check")
        say("account_logon", v["account_logon"], lambda r: f"at {r['t']:.3f}",
            "no account logon was submitted")
        say("logged_on", bool(v["logged_on"] and v["logged_on"].get("ok")),
            lambda _: f"result {v['logged_on'].get('result')}", "not logged on")
    return 0 if v["logged_on"] and v["logged_on"].get("ok") else 1


if __name__ == "__main__":
    raise SystemExit(main())
