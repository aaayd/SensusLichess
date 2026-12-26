"""harness.py - the real service (the PC build) against a folder that stands in for the unit, and a stand-in for lichess.org"""
import atexit
import json
import os
import queue
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SVC = os.path.join(HERE, "build", "host", "chesssvc.exe")
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "tests"))
TOKEN = "lip_TestTest1234"          # made up, and shorter than a real one
START = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
failed, count = [], 0


def check(name, ok, detail=""):
    global count
    count += 1
    if not ok:
        failed.append(name)
    print("%s  %s%s" % ("ok  " if ok else "FAIL", name, "" if ok else "  -> %s" % (str(detail)[:700],)), flush=True)
    return ok


def finish():
    print("%d checks, %d failed%s" % (count, len(failed), ": " + "; ".join(failed) if failed else ""), flush=True)
    os._exit(1 if failed else 0)


class Game:
    def __init__(self, gid, me="white", opp=None, clock=(600000, 5000), rated=True, variant="standard", fen="startpos"):
        self.id, self.me, self.opp, self.clock, self.rated, self.variant, self.fen = gid, me, opp or {"id": "salma", "name": "Salma", "rating": 1534}, clock, rated, variant, fen
        self.moves, self.status, self.extra, self.t = [], "started", {}, [clock[0] if clock else 2147483647] * 2

    def state(self): return dict({"type": "gameState", "moves": " ".join(self.moves), "wtime": self.t[0], "btime": self.t[1], "winc": 0, "binc": 0, "status": self.status}, **self.extra)

    def full(self):
        mine = {"id": "tester", "name": "Tester", "title": None, "rating": 1512, "provisional": True}
        w, b = (mine, self.opp) if self.me == "white" else (self.opp, mine)
        return dict({"type": "gameFull", "id": self.id, "variant": {"key": self.variant, "name": self.variant.title()}, "speed": "rapid", "perf": {"name": "Rapid"}, "rated": self.rated, "createdAt": 1796185037532,
                     "white": w, "black": b, "initialFen": self.fen, "state": self.state()}, **({"clock": {"initial": self.clock[0], "increment": self.clock[1]}} if self.clock else {}))

    def event(self, kind="gameStart", **more):
        n = len(self.moves)
        return {"type": kind, "game": dict({"fullId": self.id + "abcd", "gameId": self.id, "fen": START, "color": self.me, "source": "lobby", "speed": "rapid", "hasMoved": n > 1, "opponent": {"id": self.opp.get("id"), "username": self.opp.get("name") or "Stockfish", "rating": self.opp.get("rating"), **({"ai": self.opp["aiLevel"]} if "aiLevel" in self.opp else {})},
                "isMyTurn": (n % 2 == 0) == (self.me == "white"), "secondsLeft": 600, "id": self.id}, **more)}


def scan(state):
    """what the phone reads from the picture: the page's address, the challenge and the mailbox"""
    import cv2, numpy
    q = state["signin"]; n = q["size"]; a = numpy.array([255 - 255 * int(c) for c in q["qr"]], dtype=numpy.uint8).reshape(n, n)
    for k in (8, 5, 7, 11, 6, 9):                           # OpenCV does not find every picture in every size (tests/test_qr.py)
        text = cv2.QRCodeDetector().detectAndDecode(numpy.kron(numpy.pad(a, 4, constant_values=255), numpy.ones((k, k), dtype=numpy.uint8)))[0]
        if text: break
    page, _, rest = text.partition("#"); return page, rest[:43], rest[43:]


class Lichess:
    """what the app uses of lichess.org. Streams are queues: put() a dict for a line, None to break off"""
    def __init__(self):
        self.asked, self.games, self.streams, self.refuse, self.puzzle, self.tv, self.beat, self.slow, self.drop = [], {}, {}, {}, None, [], 0.5, 0, 0
        self.leaks = 0; self.boxes, self.logins = {}, {}                        # ppng.io: name -> messages; Lichess: one-time code -> challenge
        me = self

        class H(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"
            def log_message(self, *a): pass

            def answer(self, o, status=200):
                b = json.dumps(o).encode()
                self.send_response(status); self.send_header("Content-Type", "application/json"); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)

            def stream(self, name, first):
                q = queue.Queue(); me.streams.setdefault(name, []).append(q)
                self.send_response(200); self.send_header("Transfer-Encoding", "chunked"); self.end_headers()
                def put(b):
                    self.wfile.write(b"%x\r\n%s\r\n" % (len(b), b)); self.wfile.flush()
                try:
                    for o in first: put(json.dumps(o).encode() + b"\n")
                    while True:
                        try: o = q.get(timeout=me.beat)
                        except queue.Empty: put(b"\n"); continue
                        if o is None: self.close_connection = True; self.connection.shutdown(socket.SHUT_RDWR); break
                        if o == "end": put(b"\n"); self.wfile.write(b"0\r\n\r\n"); self.wfile.flush(); break
                        b = json.dumps(o).encode() + b"\n"; put(b[:7]); put(b[7:])                       # in two pieces, as it may come
                except OSError: pass
                me.streams[name].remove(q)

            def go(self):
                u = urllib.parse.urlparse(self.path); p = u.path; body = self.rfile.read(int(self.headers.get("Content-Length") or 0)).decode()
                me.asked.append((self.command, self.path, body, self.headers.get("User-Agent"), self.client_address[1]))
                f = dict(urllib.parse.parse_qsl(body))
                if me.slow: time.sleep(me.slow)
                for k, v in list(me.refuse.items()):
                    if k in p: return self.answer(v[1], v[0])
                if me.drop: me.drop -= 1; self.close_connection = True; self.connection.shutdown(socket.SHUT_RDWR); return
                if p.startswith("/sensuslichess-"):
                    if self.headers.get("Authorization"): me.leaks += 1
                    end = time.time() + 2.5; box = me.boxes.setdefault(p.split("-", 1)[1], [])      # held until there is something, and sometimes broken off
                    while not box and time.time() < end: time.sleep(.02)
                    if not box: self.close_connection = True; self.connection.shutdown(socket.SHUT_RDWR); return
                    b = box.pop(0).encode()
                    self.send_response(200); self.send_header("Content-Type", "text/plain"); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b); return
                if p == "/api/token":
                    import base64, hashlib
                    want = me.logins.pop(f.get("code"), None); got = base64.urlsafe_b64encode(hashlib.sha256(f.get("code_verifier", "").encode()).digest()).decode().rstrip("=")
                    ok = want == got and f.get("grant_type") == "authorization_code" and f.get("client_id") == "SensusLichess" and f.get("redirect_uri") == "https://aaayd.github.io/SensusLichess-login/"
                    return self.answer({"token_type": "Bearer", "access_token": TOKEN, "expires_in": 31536000}) if ok else self.answer({"error": "invalid_grant"}, 400)
                if p == "/api/tv/feed": return self.stream("tv", me.tv)
                if p == "/api/puzzle/next": return self.answer(me.puzzle)
                if self.headers.get("Authorization") != "Bearer " + TOKEN: return self.answer({"error": "No such token"}, 401)
                if p == "/api/account": return self.answer({"id": "tester", "username": "Tester", "perfs": {"rapid": {"rating": 1512}, "classical": {"rating": 1600}, "blitz": {"rating": 1400}, "puzzle": {"rating": 1833}}})
                if p == "/api/account/playing": return self.answer({"nowPlaying": [g.event()["game"] for g in me.games.values() if g.status == "started"]})
                if p == "/api/stream/event": return self.stream("events", [g.event() for g in me.games.values() if g.status == "started"])
                if p.startswith("/api/board/game/stream/"):
                    g = me.games.get(p.split("/")[-1])
                    return self.stream(g.id, [g.full()]) if g else self.answer({"error": "Not found"}, 404)
                if p == "/api/board/seek": return self.stream("seek", [])
                if p.startswith("/api/board/game/"):
                    _, _, _, _, gid, what, *arg = p.split("/"); g = me.games[gid]
                    if what == "move":
                        if (len(g.moves) % 2 == 0) != (g.me == "white"): return self.answer({"error": "Not your turn, or game already over"}, 400)
                        g.moves.append(arg[0]); me.tell(g)
                    elif what in ("resign", "abort"): me.end(g, "resign" if what == "resign" else "aborted", ("black" if g.me == "white" else "white") if what == "resign" else None)
                    elif what == "draw": g.extra = {g.me[0] + "draw": True} if arg[0] == "yes" else {}; me.tell(g)
                    return self.answer({"ok": True})
                if p == "/api/challenge/ai":
                    g = me.add(Game("AIGAME01", f["color"] if f["color"] != "random" else "white", {"aiLevel": int(f["level"])}, (int(f["clock.limit"]) * 1000, int(f["clock.increment"]) * 1000) if "clock.limit" in f else None, False)); return self.answer({"id": g.id}, 201)
                if p.endswith(("/accept", "/decline", "/cancel")): return self.answer({"ok": True})
                if p.startswith("/api/challenge/"): return self.answer({"id": "CHALL001", "status": "created"})
                self.answer({"error": "Not found"}, 404)
            do_GET = do_POST = go
        self.http = ThreadingHTTPServer(("127.0.0.1", 0), H); self.http.daemon_threads = True; self.http.handle_error = lambda *a: None
        self.url = "http://127.0.0.1:%d" % self.http.server_port
        threading.Thread(target=self.http.serve_forever, daemon=True).start()

    def put(self, name, o):
        for q in list(self.streams.get(name, [])): q.put(o)
    def add(self, g): self.games[g.id] = g; self.put("events", g.event()); return g
    def tell(self, g): self.put(g.id, g.state())
    def reply(self, g, move): g.moves.append(move); g.extra = {}; self.tell(g)
    def end(self, g, status, winner=None, diff=None):
        g.status = status; g.extra = {"winner": winner} if winner else {}
        self.tell(g); self.put("events", g.event("gameFinish", **({"ratingDiff": diff} if diff is not None else {})))
    def paths(self, part=""): return [a[1] for a in self.asked if part in a[1]]


class Unit:
    def __init__(self, server=None):
        import build
        self.proc = None
        atexit.register(lambda: self.proc and self.proc.kill())
        self.root = tempfile.mkdtemp(prefix="sensus-chess-")
        self.app = os.path.join(self.root, "HDD3", "Qt", "0x000000D9", "app")
        self.data = os.path.join(self.root, "HDD3", "Qt", "0x000000D9", "data")
        build.content(self.app)
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0)); self.port = s.getsockname()[1]
        self.server, self.rev, self.s = server, 0, None
        self.start()

    def start(self):
        self.proc = subprocess.Popen([SVC, "--root", self.root, "--port", str(self.port)] + (["--server", self.server.url] if self.server else []), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.rev = 0
        for _ in range(100):
            try: self.get("log"); return
            except OSError: time.sleep(0.05)
        raise SystemExit("the service does not answer")

    def kill(self): self.proc.kill(); self.proc.wait()
    def end(self): self.kill(); shutil.rmtree(self.root, ignore_errors=True)
    def log(self): return open(os.path.join(self.data, "chess.log"), encoding="utf-8", errors="replace").read()

    def call(self, method, path, **q):
        url = "http://127.0.0.1:%d/api/%s" % (self.port, path) + ("?" + urllib.parse.urlencode(q) if q else "")
        try:
            with urllib.request.urlopen(urllib.request.Request(url, method=method), timeout=20) as r: return json.loads(r.read())
        except urllib.error.HTTPError as e: return dict(json.loads(e.read()), http=e.code)

    def get(self, path, **q): return self.call("GET", path, **q)
    def post(self, path, **q): return self.call("POST", path, **q)
    def state(self):
        s = self.get("state", rev=self.rev)
        if not s.get("same"): self.s, self.rev = s, s["rev"]
        return self.s

    def until(self, what, seconds=10):
        end = time.time() + seconds
        while time.time() < end:
            s = self.state()
            try:
                if what(s): return s
            except TypeError: pass                            # no game yet
            time.sleep(0.03)
        return self.state()

    def login(self): self.post("login", token=TOKEN); return self.until(lambda s: s["user"] and s["live"])
