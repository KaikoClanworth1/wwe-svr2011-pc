"""Checks the CASData record limit (report c5e5d1) on a server of its own: a temporary data folder, the dashboard on
loopback. The live setting cas_record_limit (default 200, min 200): one below the limit is taken, at the limit
refused (RecordLimitReached, with its log line), raised on the dashboard it takes the next at once; UserContent
keeps gamespy.RECORD_LIMIT. An edited attire's UpdateRecord: the count stays, another's file / a wrong size / another
player / a gone record refused.

    python test_cas_limit_server.py [--port 8563] [--keep]
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from test_names_server import call, upload_file  # noqa: E402


def sake(server, token, func, table, values=None, recordid=None):
    """(result, recordid or None, the answer text)."""
    fields = "".join('<ns1:RecordField><ns1:name>%s</ns1:name><ns1:value><ns1:%s><ns1:value>%s</ns1:value></ns1:%s>'
                     '</ns1:value></ns1:RecordField>' % (k, t, v, t) for k, (t, v) in (values or {}).items())
    soap = ('<?xml version="1.0" encoding="UTF-8"?><SOAP-ENV:Envelope xmlns:SOAP-ENV='
            '"http://schemas.xmlsoap.org/soap/envelope/" xmlns:ns1="http://gamespy.net/sake"><SOAP-ENV:Body>'
            '<ns1:%s><ns1:gameid>2886</ns1:gameid><ns1:tableid>%s</ns1:tableid>%s%s</ns1:%s></SOAP-ENV:Body>'
            '</SOAP-ENV:Envelope>' % (func, table, "<ns1:recordid>%d</ns1:recordid>" % recordid if recordid else "",
                                      "<ns1:values>%s</ns1:values>" % fields if values is not None else "", func))
    st, r, h = call(server, "POST", "/game/SakeStorageServer/StorageServer.asmx", soap.encode("utf-8"), token,
                    {"Content-Type": "text/xml", "SOAPAction": '"http://gamespy.net/sake/%s"' % func,
                     "X-Svr-ModFree": "1"}, raw=True)
    text = r.get("text", "")
    result = text.split("Result>")[1].split("<")[0] if "Result>" in text else "?"
    rid = text.split("<recordid>")[1].split("<")[0] if "<recordid>" in text else None
    return result, rid, text


def cas_values(n):
    # (as the game sends a Paint Tool record - no file here: F00 0 skips the file checks)
    v = {"AuthorName": ("unicodeStringValue", "0"), "CreateTime": ("int64Value", 1797000000 + n),
         "DataVersion": ("int64Value", 106), "FileSize": ("intValue", 0), "ThumbSize": ("intValue", 0),
         "Version": ("intValue", 917504)}
    v.update({"F%02d" % k: ("intValue", 0) for k in range(10)})
    return v


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8563)  # (outside 8460-8499: the test tools' free-port range)
    ap.add_argument("--keep", action="store_true", help="leave the data folder")
    args = ap.parse_args()
    data = tempfile.mkdtemp(prefix="svr_caslimit_")
    out_path = os.path.join(data, "stdout.txt")
    out = open(out_path, "w")
    server = "http://127.0.0.1:%d" % args.port
    proc = subprocess.Popen([sys.executable, os.path.join(HERE, "server.py"), "--port", str(args.port), "--data", data,
                             "--local-admin", "--test-open-accounts"], stdout=out, stderr=subprocess.STDOUT)
    print("test server pid %d on port %d, data %s" % (proc.pid, args.port, data))
    ok = True

    def check(cond, what):
        nonlocal ok
        print(("ok    " if cond else "FAIL  ") + what)
        ok &= bool(cond)

    def limit_of(token, table):
        _, _, text = sake(server, token, "GetRecordLimit", table)
        return int(text.split("<limitPerOwner>")[1].split("<")[0]) if "<limitPerOwner>" in text else -1

    try:
        for _ in range(100):
            try:
                if call(server, "GET", "/api/status")[0] == 200:
                    break
            except OSError:
                pass
            time.sleep(0.2)
        st, r, _ = call(server, "POST", "/api/register", {"name": "PaintAlot", "password": "goodpass1"})
        token = r.get("token", "")
        check(st == 200 and token, "a test account")
        settings = {s["key"]: s for s in call(server, "GET", "/api/admin/settings")[1].get("settings", [])}
        spec = settings.get("cas_record_limit", {})
        check(spec.get("value") == 200 and spec.get("min") == 200 and spec.get("live") and spec.get("help")
              and spec.get("section") == "Community Creations",
              "the setting: 200, min 200, live, with help, under Community Creations")
        check(limit_of(token, "CASData") == 200 and limit_of(token, "UserContent") == 200,
              "GetRecordLimit: CASData 200, UserContent 200")

        made = [sake(server, token, "CreateRecord", "CASData", cas_values(n))[0] for n in range(199)]
        check(made.count("Success") == 199, "199 Paint Tool records taken (%d)" % made.count("Success"))
        res, rid, _ = sake(server, token, "CreateRecord", "CASData", cas_values(199))
        check(res == "Success" and rid, "one below the limit: the 200th taken (record %s)" % rid)
        res, rid, _ = sake(server, token, "CreateRecord", "CASData", cas_values(200))
        check(res == "RecordLimitReached" and not rid, "at the limit: the 201st refused (%s)" % res)
        out.flush()
        time.sleep(0.3)
        log = open(out_path, encoding="utf-8", errors="replace").read()
        check("CASData record from" in log and "200 records already (the limit is 200)" in log,
              "the refusal's log line")

        st, r, _ = call(server, "POST", "/api/admin/settings", {"cas_record_limit": 199})
        check(st == 400, "199 refused by the dashboard (min 200): %s" % r.get("error"))
        st, r, _ = call(server, "POST", "/api/admin/settings", {"cas_record_limit": 300})
        check(st == 200 and r.get("ok"), "raised to 300 on the dashboard")
        check(limit_of(token, "CASData") == 300 and limit_of(token, "UserContent") == 200,
              "GetRecordLimit now: CASData 300, UserContent still 200")
        res, rid, _ = sake(server, token, "CreateRecord", "CASData", cas_values(201))
        check(res == "Success" and rid, "raised live: the next one taken at once, no restart (record %s)" % rid)
        stored = call(server, "GET", "/api/admin/settings")[1]
        check({s["key"]: s for s in stored.get("settings", [])}["cas_record_limit"]["saved"] == 300,
              "saved for the next start")

        # -- an edited attire updates its own record (the client's reuse, c5e5d1 option 1) --
        def with_file(fid, size=3000):
            v = cas_values(0)
            v["F00"], v["FileSize"] = ("intValue", fid), ("intValue", size)
            return v
        st, r, _ = call(server, "POST", "/api/register", {"name": "OtherOne", "password": "goodpass1"})
        other = r.get("token", "")
        f1, f2, f_other = upload_file(server, token), upload_file(server, token), upload_file(server, other)
        res, rid, _ = sake(server, token, "CreateRecord", "CASData", with_file(f1))
        _, _, text = sake(server, token, "GetRecordLimit", "CASData")
        owned = int(text.split("<numOwned>")[1].split("<")[0])
        for edit in range(3):
            f_new = f2 if edit == 0 else upload_file(server, token)  # (each edit uploads its data again)
            res, _, _ = sake(server, token, "UpdateRecord", "CASData", with_file(f_new), int(rid))
            check(res == "Success", "edit %d: the record updated with the player's new file %d (%s)" % (edit + 1, f_new, res))
            # (the replaced file is freed - its bytes don't count against quota_mb any more)
            _, _, h = call(server, "GET", "/game/SakeFileServer/download.aspx?fileid=%d" % f1, None, token)
            check(h.get("Sake-File-Result") == "4", "edit %d: the replaced file %d freed" % (edit + 1, f1))
            f1 = f_new
        _, _, text = sake(server, token, "GetRecordLimit", "CASData")
        check(int(text.split("<numOwned>")[1].split("<")[0]) == owned, "after 3 edits: still %d records" % owned)
        res, _, _ = sake(server, token, "UpdateRecord", "CASData", with_file(f_other), int(rid))
        check(res == "NoPermission", "an update pointing at another player's file refused (%s)" % res)
        res, _, _ = sake(server, token, "UpdateRecord", "CASData", with_file(f1, 2999), int(rid))  # (f1: the current file)
        check(res == "NoPermission", "an update with the wrong size refused (%s)" % res)
        res, _, _ = sake(server, other, "UpdateRecord", "CASData", with_file(f_other), int(rid))
        check(res == "NotOwned", "another player can't update it (%s)" % res)
        res, _, _ = sake(server, token, "UpdateRecord", "CASData", with_file(f1), 999999)
        check(res == "RecordNotFound", "a gone record: RecordNotFound (%s) - the client makes a new one" % res)
    finally:
        proc.terminate()
        try:
            proc.wait(10)
        except subprocess.TimeoutExpired:
            proc.kill()
        print("test server pid %d stopped" % proc.pid)
        out.close()
        if not args.keep:
            shutil.rmtree(data, ignore_errors=True)
    print("ALL OK" if ok else "FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
