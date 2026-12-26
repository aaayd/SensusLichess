#!/usr/bin/env python3
"""The published login page in a real browser (Edge, without a window), the real ppng.io and the real Lichess. Only the tap on "Allow" is missing."""
import html, os, re, shutil, subprocess, tempfile, urllib.parse, urllib.request
from harness import Unit, check, finish, scan
EDGE = next(p for p in (os.path.join(os.environ.get(v, ""), r"Microsoft\Edge\Application\msedge.exe") for v in ("ProgramFiles(x86)", "ProgramFiles")) if os.path.isfile(p))
def browse(url):
    d = tempfile.mkdtemp(prefix="edge-")
    try: return html.unescape(subprocess.run([EDGE, "--headless", "--disable-gpu", "--no-first-run", "--user-data-dir=" + d, "--virtual-time-budget=40000", "--dump-dom", url], capture_output=True, timeout=40).stdout.decode("utf-8", "replace"))
    finally: shutil.rmtree(d, ignore_errors=True)
class Stay(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *a): return None
u = Unit(); u.post("signin"); page, ch, box = scan(u.state())
t = browse(page + "#" + ch + box); link = (re.search(r'href="(https://lichess\.org/oauth\?[^"]+)"', t) or [0, ""])[1]; q = dict(urllib.parse.parse_qsl(link.partition("?")[2]))
check("the page leads to Lichess with the car's challenge", q.get("code_challenge") == ch and q.get("state") == box and q.get("redirect_uri") == page and q.get("scope") == "board:play challenge:read challenge:write puzzle:read", (link, t[-900:]))
try: r = urllib.request.build_opener(Stay).open(urllib.request.Request(link, headers={"User-Agent": "SensusLichess-test"}), timeout=15); code, to = r.status, r.read(300)
except urllib.error.HTTPError as e: code, to = e.code, e.headers.get("Location", "")
check("Lichess takes that and asks for the login", code == 303 and str(to).startswith("/login?referrer=%2Foauth"), (code, to))
t = browse(page + "?" + urllib.parse.urlencode(dict(code="liu_NotARealCodeNotARealCode", state=box))); check("back from Lichess the page tells the car", ">Done<" in t, t[-900:])
s = u.until(lambda s: s["signin"]["state"] == "failed", 20); check("the car fetched it and asked Lichess, which knows no such code", "did not accept" in s["signin"]["why"], s["signin"]["why"])
u.post("signin"); _, _, box = scan(u.state()); t = browse(page + "?" + urllib.parse.urlencode(dict(error="access_denied", state=box))); s = u.until(lambda s: s["signin"]["state"] == "failed", 20); check("not allowed on the phone", ">Not logged in<" in t and "not allowed" in s["signin"]["why"], (t[-300:], s["signin"]["why"]))
check("no code in the log", "liu_" not in u.log() and box not in u.log()); u.end(); finish()
