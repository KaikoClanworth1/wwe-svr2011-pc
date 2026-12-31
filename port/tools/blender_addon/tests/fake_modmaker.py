# A stand-in for the Mod Maker's side of the link (modmaker/blender_link.cpp), for testing the add-on without the
# app: the same pairing and frames, and a table of request functions. Test use only; it is not shipped.
import os
import socket
import sys
import threading

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "svr2011_companion"))
import wire


class FakeModMaker:
    def __init__(self, code, port=0):
        self.code, self.handlers, self.fails = code, {}, 0
        self.listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.listener.bind((wire.HOST, port))
        self.listener.listen(2)
        self.port = self.listener.getsockname()[1]
        self.client, self.session = None, ""
        threading.Thread(target=self._run, daemon=True).start()

    def on(self, name, fn):
        self.handlers[name] = fn

    def _run(self):
        while True:
            try:
                c, _ = self.listener.accept()
            except OSError:
                return
            try:
                self._serve(c)
            except (OSError, ValueError, ConnectionError, KeyError, AttributeError, TypeError):
                pass
            self.client = None
            c.close()

    def _serve(self, c):
        c.settimeout(10)
        hello = wire._read_frame(c)
        theirs = hello["args"]["nonce"]
        if hello.get("req") != "hello" or len(theirs) < 16:
            return
        mine = os.urandom(16).hex()
        wire._send_frame(c, {"id": hello["id"], "ok": True, "nonce": mine, "app": "fake", "protocol": 1})
        auth = wire._read_frame(c)
        if auth.get("req") != "auth" or auth["args"].get("proof") != wire.proof(self.code, "blender", mine, theirs):
            self.fails += 1
            wire._send_frame(c, {"id": auth.get("id"), "ok": False, "error": "The code is not the one the Mod Maker shows."})
            return
        self.session = os.urandom(16).hex()
        wire._send_frame(c, {"id": auth["id"], "ok": True, "proof": wire.proof(self.code, "modmaker", theirs, mine), "session": self.session})
        self.client = c
        c.settimeout(None)
        while True:
            msg = wire._read_frame(c)
            if msg.get("session") != self.session:
                return
            if "req" not in msg:
                continue
            fn = self.handlers.get(msg["req"])
            answer = {"id": msg["id"]}
            if fn is None:
                answer.update(ok=False, error="unknown request")
            else:
                answer.update(fn(msg.get("args") or {}) or {})
                answer.setdefault("ok", True)
            wire._send_frame(c, answer)

    def send(self, name, args):
        wire._send_frame(self.client, {"id": 900, "req": name, "session": self.session, "args": args})

    def close(self):
        self.listener.close()
