# The link to the SvR2011 Mod Maker (docs/BLENDER_COMPANION.md). No bpy in here: plain sockets and JSON, so the
# same file is tested outside Blender.
#
# TCP to 127.0.0.1 only. A frame is b"SVRL" + length (big-endian u32) + UTF-8 JSON. Pairing: both sides prove they
# know the code the Mod Maker shows, with HMAC-SHA256 over two fresh nonces; the code itself is never sent.
# After that a frame is a named request {"id", "req", "session", "args"} or its answer {"id", "ok", ...}.
# Nothing received is ever run: requests are looked up in a fixed table of functions (Link.on).
import hashlib
import hmac
import json
import os
import queue
import socket
import struct
import threading

HOST = "127.0.0.1"
FIRST_PORT, PORTS = 47611, 10
FRAME_MAX = 1 << 20
PROTOCOL = 1


class LinkError(Exception):
    """Something to tell the user, in plain words."""


def _send_frame(sock, obj):
    data = json.dumps(obj, ensure_ascii=False).encode("utf-8")
    if len(data) > FRAME_MAX:
        raise LinkError("That message is too big for the link.")
    sock.sendall(b"SVRL" + struct.pack(">I", len(data)) + data)


def _read_exact(sock, n):
    buf = b""
    while len(buf) < n:
        part = sock.recv(n - len(buf))
        if not part:
            raise ConnectionError("closed")
        buf += part
    return buf


def _read_frame(sock):
    head = _read_exact(sock, 8)
    size = struct.unpack(">I", head[4:])[0]
    if head[:4] != b"SVRL" or size > FRAME_MAX:
        raise ConnectionError("not the Mod Maker")
    obj = json.loads(_read_exact(sock, size).decode("utf-8"))
    if not isinstance(obj, dict):
        raise ConnectionError("not the Mod Maker")
    return obj


def proof(code, who, first, second):
    return hmac.new(code.encode("utf-8"), ("%s:%s:%s" % (who, first, second)).encode("utf-8"), hashlib.sha256).hexdigest()


def safe_name(rel):
    """A file name a request gave, inside its job folder: None when it would leave it."""
    if not isinstance(rel, str) or not rel or len(rel) > 200:
        return None
    norm = os.path.normpath(rel)
    if os.path.isabs(norm) or ":" in norm or "~" in norm or norm.startswith("..") or norm.startswith(("\\", "/")):
        return None
    for part in norm.replace("\\", "/").split("/"):
        stem = part.split(".")[0].lower()
        if part.endswith((".", " ")) or stem in _DEVICES or (len(stem) == 4 and stem[:3] in ("com", "lpt") and stem[3].isdigit()):
            return None
    return norm


_DEVICES = ("con", "prn", "aux", "nul", "conin$", "conout$")


def inside(folder, rel):
    """<folder>/<rel> for a name a request gave, or None: the name must be safe and where it really is (links
    followed) must still be inside the folder."""
    name = safe_name(rel)
    if not name or not os.path.isdir(folder):
        return None
    root = os.path.realpath(folder)
    real = os.path.realpath(os.path.join(root, name))
    if not os.path.normcase(real).startswith(os.path.normcase(root) + os.sep):
        return None
    return real


class Link:
    def __init__(self):
        self.sock = None
        self.session = ""
        self.app = ""
        self.inbox = queue.Queue()
        self.handlers = {}   # request name -> function(args) -> dict of answer fields (or raises LinkError)
        self.waiting = {}    # our request id -> done(ok, answer)
        self.next_id = 1
        self.lock = threading.Lock()
        self.lost = False    # the connection ended by itself (pump reports it once)

    @property
    def connected(self):
        return self.sock is not None

    def on(self, name, fn):
        self.handlers[name] = fn

    def connect(self, code, port=0, blender=""):
        """Pairs with the Mod Maker. port 0: the first of its ports that answers."""
        self.close()
        code = code.strip().upper()
        if not code:
            raise LinkError("Type the code the Mod Maker shows (its Blender button, top right).")
        sock = None
        for p in ([port] if port else range(FIRST_PORT, FIRST_PORT + PORTS)):
            try:
                sock = socket.create_connection((HOST, p), timeout=2)
                break
            except OSError:
                sock = None
        if sock is None:
            raise LinkError("The Mod Maker does not answer. Open it and switch on Blender > Let Blender connect.")
        try:
            sock.settimeout(5)
            mine = os.urandom(16).hex()
            _send_frame(sock, {"id": 1, "req": "hello", "args": {"nonce": mine, "blender": blender, "protocol": PROTOCOL}})
            hello = _read_frame(sock)
            theirs = hello.get("nonce", "")
            if not hello.get("ok") or not isinstance(theirs, str) or len(theirs) < 16:
                raise LinkError("That port is not the Mod Maker.")
            _send_frame(sock, {"id": 2, "req": "auth", "args": {"proof": proof(code, "blender", theirs, mine)}})
            auth = _read_frame(sock)
            if not auth.get("ok"):
                raise LinkError(auth.get("error") or "The code is not the one the Mod Maker shows.")
            # the other side must know the code too: something else on the port can't pose as the Mod Maker
            if not hmac.compare_digest(str(auth.get("proof", "")), proof(code, "modmaker", mine, theirs)):
                raise LinkError("That program is not the Mod Maker (it does not know the code).")
            sock.settimeout(None)
        except (OSError, ValueError, ConnectionError):
            sock.close()
            raise LinkError("The Mod Maker closed the connection. Check the code and try again.")
        except LinkError:
            sock.close()
            raise
        self.sock, self.session, self.app, self.lost = sock, auth.get("session", ""), hello.get("app", ""), False
        threading.Thread(target=self._reader, args=(sock,), daemon=True).start()

    def _reader(self, sock):
        try:
            while True:
                self.inbox.put(_read_frame(sock))
        except (OSError, ValueError, ConnectionError):
            pass
        if self.sock is sock:
            self.lost = True

    def close(self):
        sock, self.sock = self.sock, None
        if sock is not None:
            try:
                sock.close()
            except OSError:
                pass
        waiting, self.waiting = self.waiting, {}
        for done in waiting.values():
            if done:
                done(False, {"error": "The connection to the Mod Maker ended."})

    def request(self, name, args=None, done=None):
        """Sends a named request; done(ok, answer) is called from pump()."""
        if self.sock is None:
            raise LinkError("Not connected to the Mod Maker.")
        with self.lock:
            rid = self.next_id
            self.next_id += 1
            self.waiting[rid] = done
            try:
                _send_frame(self.sock, {"id": rid, "req": name, "session": self.session, "args": args or {}})
            except OSError:
                self.waiting.pop(rid, None)
                raise LinkError("The connection to the Mod Maker ended.")
        return rid

    def pump(self):
        """On the main thread, often: answers go to their callers, the Mod Maker's requests to their functions.
        -> True when the connection ended by itself since the last call."""
        while True:
            try:
                msg = self.inbox.get_nowait()
            except queue.Empty:
                break
            name = msg.get("req")
            if name is None:
                done = self.waiting.pop(msg.get("id"), None)
                if done:
                    done(bool(msg.get("ok")), msg)
                continue
            if not hmac.compare_digest(str(msg.get("session", "")), self.session):
                continue
            answer = {"id": msg.get("id"), "session": self.session}
            fn = self.handlers.get(name)
            if fn is None:
                answer.update(ok=False, error="This add-on does not know the request \"%s\"." % name)
            else:
                try:
                    answer.update(fn(msg.get("args") or {}) or {})
                    answer["ok"] = True
                except LinkError as e:
                    answer.update(ok=False, error=str(e))
            try:
                with self.lock:
                    _send_frame(self.sock, answer)
            except (OSError, AttributeError, LinkError):
                pass
        if self.lost:
            self.lost = False
            self.close()
            return True
        return False
