#!/usr/bin/env python3
"""The service against the stand-in for Lichess.  python tests/test_service.py [car|two|signin|games|rest]"""
import sys
import time
from harness import TOKEN, Game, Lichess, Unit, check, finish, scan

part = sys.argv[1] if len(sys.argv) > 1 else ""
L = Lichess(); u = Unit(L)
MATE = {"game": {"pgn": "e4 e5 Bc4 Nc6 Qh5 Nf6"}, "puzzle": {"id": "aaaaa", "rating": 700, "solution": ["h5f7"], "themes": ["mateIn1", "short"], "initialPly": 5}}
TWO = {"game": {"pgn": ""}, "puzzle": {"id": "btdRy", "rating": 1318, "solution": ["g4g3", "h2g3", "h3e6"], "themes": ["endgame"], "fen": "7k/pp4p1/4Q2B/7p/3P2r1/2P3Pq/7P/5RK1 b - - 1 1", "lastMove": "f4h6"}}

if part == "car":
    # the computer in the car: a whole game without any connection
    import random
    u.post("local", level=1, color="black"); s = u.until(lambda s: s["g"]["ply"] == 1); check("it begins as white", s["g"]["ply"] == 1 and s["g"]["me"] == "b" and s["g"]["local"] and s["g"]["white"]["name"] == "Offline computer", s["g"])
    m = s["g"]["legal"][0]; u.post("move", uci=m); s = u.until(lambda s: s["g"]["ply"] == 3); check("and answers", s["g"]["ply"] == 3)
    before = s["g"]["board"]; u.kill(); u.start(); s = u.state(); check("the game survives a restart", s["games"] and s["games"][0]["id"] == "local" and s["games"][0]["myTurn"], s["games"])
    u.post("open", id="local"); s = u.until(lambda s: s["g"]["ply"] == 3); check("and goes on where it was", s["g"]["board"] == before and s["g"]["legal"], s["g"])
    u.post("act", what="back"); s = u.state(); check("a move taken back", s["g"]["ply"] == 1 and s["g"]["turn"] == "b", s["g"]["ply"]); check("no more to take back", "no move" in u.post("act", what="back")["error"])
    check("no draw offers", "plays on" in u.post("act", what="draw")["error"]); u.post("act", what="resign"); s = u.state(); check("resigned", s["g"]["over"] and s["g"]["winner"] == "w" and not s["games"], s["g"])
    u.post("act", what="again"); s = u.state(); check("again, colours changed", s["g"]["me"] == "w" and s["g"]["ply"] == 0 and not s["g"]["over"])
    u.post("local", level=8, color="white"); u.post("move", uci="e2e4"); time.sleep(.3); t = time.time(); u.post("act", what="back"); s = u.state(); time.sleep(1); s = u.state(); check("taking back while it thinks", s["g"]["ply"] == 0 and time.time() - t < 2, s["g"]["ply"])
    random.seed(4); u.post("local", level=3, color="white"); end = time.time() + 50
    while time.time() < end:
        s = u.until(lambda s: s["g"]["over"] or s["g"]["legal"], 5)
        if s["g"]["over"]: break
        u.post("move", uci=random.choice(s["g"]["legal"]))
    check("a whole game to its end: %s after %d half-moves" % (s["g"]["status"], s["g"]["ply"]), s["g"]["over"] and s["g"]["status"] in ("mate", "stalemate", "repetition", "fifty", "draw") and (s["g"]["status"] != "mate" or s["g"]["winner"] == "b"), s["g"]["status"])
    check("nothing went online", not L.asked, L.asked); check("no trouble in the log", "could not" not in u.log() and "level 3:" in u.log(), u.log()[-300:])
    u.end(); finish()
if part == "two":
    # two people at one screen: every rule, the clocks, the turning board, and nothing lost
    import os
    G = lambda: u.state()["g"]
    def play(moves):
        for m in moves.split():
            r = u.post("move", uci=m)
            if not r.get("ok"): return m + ": " + str(r)
        return ""
    def begin(moves="", **q): u.post("two", **dict(dict(min=0, inc=0), **q)); return play(moves)
    def saved(times, moves): u.post("home"); u.kill(); open(os.path.join(u.data, "two.txt"), "w", newline="").write(times + " " + moves); u.start()
    begin(); g = G(); check("White begins, with nobody logged in", g["two"] and g["turn"] == g["me"] == g["below"] == "w" and len(g["legal"]) == 20 and g["white"]["name"] == "White" and not g["clock"] and not g["local"], g)
    u.post("move", uci="e2e4"); g = G(); check("then Black moves on the same screen, and the board turns", g["turn"] == g["me"] == g["below"] == "b" and len(g["legal"]) == 20, g)
    check("White cannot move for Black", "not possible" in u.post("move", uci="d2d4")["error"]); u.post("move", uci="e7e5"); check("and it turns back", G()["below"] == "w")
    u.post("set", key="rotate", value=0); play("g1f3"); g = G(); check("switched off, it stays as it is", not u.state()["rotate"] and g["turn"] == "b" and g["below"] == "w" and g["legal"], g["below"]); play("b8c6"); check("move after move", G()["below"] == "w")
    before = G()["board"]; u.kill(); u.start(); s = u.state(); check("kept over a restart, the setting too", s["games"] and s["games"][0]["id"] == "two" and not s["games"][0]["black"] and not s["rotate"], s["games"]); u.post("open", id="two"); check("and goes on where it was", G()["board"] == before and G()["ply"] == 4)
    u.post("set", key="rotate", value=1); play("f1b5"); check("switched on, it turns at once", G()["below"] == "b")
    for n in range(5): u.post("act", what="back")
    g = G(); check("every move can be taken back, one by one", g["ply"] == 0 and g["turn"] == "w" and "no move" in u.post("act", what="back")["error"], g["ply"])
    begin("f2f3 e7e5 g2g4 d8h4"); g = G(); check("checkmate, Black wins", g["over"] and g["status"] == "mate" and g["winner"] == "b" and not u.state()["games"], g); check("nothing after the end", "not your move" in u.post("move", uci="a2a3")["error"] and "over" in u.post("act", what="back")["error"])
    u.post("act", what="again"); check("play again", G()["ply"] == 0 and not G()["over"] and G()["two"])
    e = begin("e2e4 a7a6 e4e5 d7d5 e5d6 g8f6 g1f3 g7g6 f1e2 f8g7 e1g1 e8g8 d6c7 a6a5 c7b8n"); g = G(); check("en passant, castling on both sides and a new knight", not e and g["board"][1] == "N" and g["board"][5:7] == "rk" and g["board"][61:63] == "RK", (e, g["board"]))
    begin("g1f3 g8f6 f3g1 f6g8 g1f3 g8f6 f3g1 f6g8"); check("the same position three times", G()["status"] == "repetition" and G()["over"] and G()["winner"] == "", G()["status"])
    begin("e2e3 a7a5 d1h5 a8a6 h5a5 h7h5 h2h4 a6h6 a5c7 f7f6 c7d7 e8f7 d7b7 d8d3 b7b8 d3h7 b8c8 f7g6 c8e6"); check("stalemate", G()["status"] == "stalemate" and G()["winner"] == "", G()["status"])
    begin("e2e4 e7e5 g1f3"); u.post("act", what="resign"); g = G(); check("whoever is to move resigns", g["status"] == "resign" and g["winner"] == "w", g["winner"]); begin("e2e4 e7e5"); u.post("act", what="draw"); check("agreed draw", G()["status"] == "agreed" and G()["winner"] == ""); begin("e2e4"); u.post("act", what="abort"); check("cancelled", G()["status"] == "aborted" and not u.state()["games"])
    # the clocks
    begin("e2e4", min=5, inc=3); time.sleep(.5); g = G(); check("no clock runs before both have moved", g["clock"] and g["run"] == "" and g["w"] == g["b"] == 300000, (g["run"], g["w"]))
    play("e7e5"); u.until(lambda s: s["g"]["run"] == "w", 2); time.sleep(1); play("d2d4"); g = G(); check("time is taken and 3 s are added", 301000 < g["w"] < 302300 and g["b"] == 300000, (g["w"], g["b"])); u.until(lambda s: s["g"]["run"] == "b", 2); time.sleep(.6); play("d7d5"); g = G(); check("the same for Black", 301500 < g["b"] < 302800, g["b"])
    time.sleep(4); s = u.until(lambda s: s["g"]["run"] == "w", 2); g = u.get("state", rev=0)["g"]; check("the clock stands still while nobody sees the board", g["w"] > 297500, g["w"])
    w = g["w"]; u.post("home"); time.sleep(1); u.post("open", id="two"); check("also on the start page", abs(G()["w"] - w) < 700, (w, G()["w"]))
    u.post("local", level=1, color="white"); s = u.state(); check("a game with the computer beside it", s["g"]["local"] and not s["g"]["two"]); u.post("home"); s = u.state(); check("both are kept", sorted(x["id"] for x in s["games"]) == ["local", "two"], s["games"])
    u.post("open", id="two"); check("each with its own moves", G()["two"] and G()["ply"] == 4); u.post("open", id="local"); check("and the other", G()["local"] == 1 or G()["local"] is True, G()["local"]); check("which has none", G()["ply"] == 0)
    saved("60000 0 1200 50000", "e2e4 e7e5"); u.post("open", id="two"); s = u.until(lambda s: s["g"]["over"], 5); check("time is up", s["g"]["status"] == "outoftime" and s["g"]["winner"] == "b" and s["g"]["w"] == 0, s["g"]["status"])
    for name, text in (("nonsense", "hello"), ("numbers without an end", "60000 0 12"), ("no time left", "60000 0 0 0"), ("nothing", "")):
        u.post("home"); u.kill(); open(os.path.join(u.data, "two.txt"), "w", newline="").write(text); u.start(); s = u.state(); check("a spoilt file is ignored: " + name, not [x for x in s["games"] if x["id"] == "two"], s["games"])
    saved("0 0 0 0", "e2e4 e7e5 zzzz"); u.post("open", id="two"); check("a spoilt move ends the list", G()["ply"] == 2 and G()["legal"], G()["ply"])
    check("impossible times", "not possible" in u.post("two", min=999, inc=0)["error"])
    import random
    random.seed(7); begin(min=10, inc=0); end = time.time() + 25
    while time.time() < end and not G()["over"]: u.post("move", uci=random.choice(G()["legal"]))
    g = G(); check("a whole game to its end: %s after %d half-moves" % (g["status"], g["ply"]), g["over"] and g["status"] in ("mate", "stalemate", "repetition", "fifty", "draw"), g["status"])
    check("nothing went online", not L.asked, L.asked); check("no trouble in the log", "could not" not in u.log(), u.log()[-300:]); u.end(); finish()
if part == "signin":
    # the login by phone; the picture is read as a phone would
    u.post("signin"); s = u.state(); page, ch, box = scan(s); check("the picture leads to our page", page == "https://aaayd.github.io/SensusLichess-login/" and len(ch) == 43 and len(box) == 22 and s["signin"]["state"] == "wait", (page, len(ch), len(box)))
    u.until(lambda s: L.paths(box)); L.logins["liu_OneTime12345"] = ch; L.boxes[box] = ["nonsense", "code bad/../code", "code liu_OneTime12345"]
    s = u.until(lambda s: s["user"] and not s["signin"], 12); check("logged in with nothing typed", s["user"] and s["user"]["name"] == "Tester" and s["saved"] and s["signin"] is None, s["signin"] and s["signin"]["state"])
    n = len(L.paths("/sensuslichess-")); time.sleep(5); check("the mailbox is left alone then", len(L.paths("/sensuslichess-")) == n)
    u.kill(); u.start(); check("the login is kept", u.until(lambda s: s["user"])["user"] is not None); u.post("logout")
    u.post("signin"); _, ch2, box2 = scan(u.state()); check("each picture is new", ch2 != ch and box2 != box)
    L.boxes[box2] = ["denied"]; s = u.until(lambda s: s["signin"]["state"] == "failed", 8); check("not allowed on the phone", "not allowed" in s["signin"]["why"], s["signin"]["why"])
    u.post("signin"); _, ch3, box3 = scan(u.state()); L.logins["liu_Foreign12345"] = "x" * 43; L.boxes[box3] = ["code liu_Foreign12345"]; s = u.until(lambda s: s["signin"]["state"] == "failed", 8); check("a code that belongs to another picture is worth nothing", "did not accept" in s["signin"]["why"] and not s["user"], s["signin"]["why"])
    u.post("signin"); _, ch4, box4 = scan(u.state()); L.refuse["/sensuslichess-"] = (429, {"error": "limit"}); s = u.until(lambda s: "busy" in s["signin"]["why"], 8); check("a busy mailbox is said", s["signin"]["state"] == "wait" and "busy" in s["signin"]["why"], s["signin"]["why"]); L.refuse.clear()
    u.post("signin/stop"); n = len(L.asked); time.sleep(5); check("leaving the page ends it", u.state()["signin"] is None and len(L.asked) <= n + 1, L.asked[n:])
    u.post("signin"); _, ch5, box5 = scan(u.state()); L.logins["liu_Again1234567"] = ch5; u.until(lambda s: L.paths(box5)); L.drop = 2; L.boxes[box5] = ["code liu_Again1234567"]; s = u.until(lambda s: s["user"], 20); check("broken connections do not spoil it", s["user"] is not None, s["signin"])
    check("the login never goes to the mailbox", len(L.paths("/sensuslichess-")) > 5 and L.leaks == 0, L.leaks)
    t = u.log(); check("nothing secret in the log", not [x for x in (ch, box, box5, "liu_", TOKEN, "code_verifier") if x in t]); u.end(); finish()
if part != "rest":
    s = u.state(); check("starts without a login and goes nowhere by itself", s["user"] is None and not s["saved"] and s["g"] is None and not L.asked, (s, L.asked))
    check("no game without a login", "Log in" in u.post("seek", min=10, inc=0, rated=0)["error"])
    u.post("login", token="lip_WrongWrongWrong"); s = u.until(lambda s: s["loginError"]); check("a wrong code is refused", "does not know" in s["loginError"] and s["user"] is None, s)
    s = u.login(); check("login", s["user"] == dict(rapid=1512, classical=1600, blitz=1400, puzzle=1833, name="Tester") and s["saved"], s["user"])
    check("every request names the app", all(a[3] == "SensusLichess/1.0.0" for a in L.asked), L.asked[:2])
    # an opponent is looked for and found
    check("too fast for apps", "8 minutes" in u.post("seek", min=3, inc=0, rated=0)["error"])
    u.post("seek", min=10, inc=5, rated=1); s = u.until(lambda s: s["seek"] and L.streams.get("seek")); check("search", s["seek"]["minutes"] == 10 and L.asked[-1][2] == "rated=true&time=10&increment=5&variant=standard", L.asked[-1])
    g = Game("GAMEAAA1", "black"); L.add(g); L.put("seek", "end")
    s = u.until(lambda s: s["g"]["loaded"]); G = s["g"]
    check("the game opens by itself", G["id"] == g.id and G["me"] == "b" and G["below"] == "b" and G["white"]["name"] == "Salma" and G["black"]["unsure"] and s["seek"] is None and G["legal"] == [] and G["run"] == "", G)
    t = time.time(); L.reply(g, "e2e4"); s = u.until(lambda s: s["g"]["ply"] == 1); check("the other's move arrives, %d ms" % ((time.time() - t) * 1000), s["g"]["last"] == "e2e4" and len(s["g"]["legal"]) == 20 and s["g"]["abort"], s["g"])
    check("an impossible move is not sent", "not possible" in u.post("move", uci="e7e4")["error"] and not L.paths("/move/"))
    L.slow = 0.4; u.post("move", uci="c7c5"); s = u.state(); check("one's own shows at once", s["g"]["pending"] and s["g"]["board"][26] == "p" and s["g"]["san"] == ["e4", "c5"] and s["g"]["turn"] == "w", s["g"]); L.slow = 0
    s = u.until(lambda s: not s["g"]["pending"]); check("and is confirmed", g.moves == ["e2e4", "c7c5"] and s["g"]["ply"] == 2 and s["g"]["run"] == "w", s["g"])
    L.reply(g, "g1f3"); u.until(lambda s: s["g"]["ply"] == 3); u.post("move", uci="d7d6"); u.until(lambda s: s["g"]["ply"] == 4 and not s["g"]["pending"])
    check("moves go over one kept connection", len({a[4] for a in L.asked if "/move/" in a[1]}) == 1)
    r = u.get("at", ply=1); check("an earlier position", r["ply"] == 1 and r["last"] == "e2e4" and r["board"][36] == "P" and r["board"][10] == "p", r)
    # the connection breaks: moves made meanwhile arrive with the new one
    L.put(g.id, None); s = u.until(lambda s: s["g"]["net"] == "lost", 4); lost = s["g"]["net"] == "lost"; g.moves += ["d2d4"]; s = u.until(lambda s: s["g"]["ply"] == 5 and s["g"]["net"] == "ok"); check("a broken connection is made anew", lost and s["g"]["ply"] == 5 and s["g"]["net"] == "ok", (lost, s["g"]["net"], s["g"]["ply"]))
    L.drop = 1; u.post("move", uci="c5d4"); s = u.until(lambda s: s["g"]["ply"] == 6 and not s["g"]["pending"]); check("a move whose connection broke is sent again", g.moves[-1] == "c5d4" and g.moves.count("c5d4") == 1, g.moves)
    L.reply(g, "f3d4"); u.until(lambda s: s["g"]["ply"] == 7); L.refuse["/move/"] = (400, {"error": "Something odd"}); u.post("move", uci="g8f6"); s = u.until(lambda s: s["note"] == "Something odd"); check("a refused move is taken back and explained", not s["g"]["pending"] and s["g"]["ply"] == 7 and s["note"] == "Something odd", s["note"]); L.refuse.clear()
    g.extra = {"wdraw": True}; L.tell(g); s = u.until(lambda s: s["g"]["draw"]); check("a draw is offered", s["g"]["draw"] == "they")
    u.post("act", what="nodraw"); s = u.until(lambda s: not s["g"]["draw"]); check("and declined", L.paths("/draw/no"))
    g.moves = g.moves[:5]; L.tell(g); s = u.until(lambda s: s["g"]["ply"] == 5); check("moves taken back", s["g"]["san"][-1] == "d4" and s["g"]["turn"] == "b", s["g"]["san"])
    L.put(g.id, {"type": "opponentGone", "gone": True, "claimWinInSeconds": 1}); s = u.until(lambda s: s["g"]["gone"] >= 0); check("the other one leaves", 0 <= s["g"]["gone"] <= 1, s["g"]["gone"]); u.post("act", what="claim"); u.until(lambda s: L.paths("claim-victory"), 3); check("the win is claimed", L.paths("claim-victory"))
    L.end(g, "timeout", "black", 7); s = u.until(lambda s: s["g"]["over"] and s["g"]["diff"] is not None); check("the end, with the rating", s["g"]["winner"] == "b" and s["g"]["diff"] == 7 and s["g"]["legal"] == [], s["g"])
    s = u.until(lambda s: not s["games"]); check("it leaves the list", s["games"] == [], s["games"])
    u.post("act", what="rematch"); s = u.until(lambda s: L.paths("/challenge/salma")); a = [x for x in L.asked if "/challenge/salma" in x[1]][-1]; check("rematch, colours changed", "color=white" in a[2] and "clock.limit=600&clock.increment=5" in a[2] and s["sent"] == "salma", a)
    u.until(lambda s: False, 0.4); L.put("events", {"type": "challengeDeclined", "challenge": {"id": "CHALL001"}}); s = u.until(lambda s: s["sent"] is None); check("declined", "does not want" in s["note"], s["note"])
    for a, b in (("mate", "white"), ("resign", "black")):
        g = L.add(Game("GAME" + a[:4], "white")); u.post("open", id=g.id); u.until(lambda s: s["g"]["loaded"]); L.end(g, a, b); s = u.until(lambda s: s["g"]["over"]); check("over by " + a, s["g"]["winner"] == b[0] and s["g"]["status"] == a)
    log = u.log(); check("the code is not in the log", TOKEN[4:] not in log and "Wrong" not in log); check("no thread or memory trouble", "could not" not in log, log[-600:])

if part != "games":
    # puzzles and TV need no login
    L.puzzle = MATE; u.post("puzzle", level="harder"); s = u.until(lambda s: s["g"]["loaded"]); G = s["g"]
    check("a puzzle out of a game's moves", G["board"][31] == "Q" and G["me"] == "w" and G["last"] == "g8f6" and G["puzzle"]["rating"] == 700 and "difficulty=harder" in L.paths("puzzle")[-1], G)
    u.post("move", uci="c4f7"); s = u.until(lambda s: s["g"]["puzzle"]["state"] == "wrong"); check("a wrong move stays off the board", s["g"]["puzzle"]["state"] == "wrong" and s["g"]["ply"] == 0)
    u.post("move", uci="h5f7"); s = u.state(); check("mate solves it", s["g"]["puzzle"]["state"] == "solved" and s["g"]["over"] and s["g"]["san"] == ["Qxf7#"] and s["g"]["puzzle"]["helped"], s["g"])
    L.puzzle = TWO; u.post("puzzle"); u.until(lambda s: s["g"]["id"] == "btdRy"); u.post("puzzle/help"); s = u.state(); check("a hint", s["g"]["puzzle"]["hint"] == "g4", s["g"]["puzzle"])
    u.post("move", uci="g4g3"); s = u.until(lambda s: s["g"]["ply"] == 2, 3); check("the answer comes by itself", s["g"]["last"] == "h2g3" and s["g"]["puzzle"]["state"] == "play", s["g"]); u.post("move", uci="h3e6"); s = u.state(); check("solved", s["g"]["puzzle"]["state"] == "solved")
    u.post("puzzle"); u.until(lambda s: s["g"]["loaded"] and not s["g"]["over"]); u.post("puzzle/help", all=1); s = u.until(lambda s: s["g"]["over"], 6); check("the solution is played", s["g"]["ply"] == 3 and s["g"]["puzzle"]["state"] == "shown", s["g"])
    L.puzzle = {"nothing": 1}; u.post("puzzle"); s = u.until(lambda s: s["note"]); check("nonsense instead of a puzzle", "cannot be shown" in s["note"], s["note"])
    L.tv = [{"t": "featured", "d": {"id": "TVTVTV01", "orientation": "black", "players": [{"color": "white", "user": {"name": "Anna", "title": "GM", "id": "anna"}, "rating": 2922, "seconds": 55}, {"color": "black", "user": {"name": "Ben", "id": "ben"}, "rating": 2965, "seconds": 50}], "fen": "K7/8/6p1/3b3p/3k3P/8/6P1/8 w - - 0 60"}}]
    u.post("tv"); s = u.until(lambda s: s["g"]["loaded"]); check("TV", s["g"]["white"]["title"] == "GM" and s["g"]["below"] == "b" and s["g"]["w"] == 55000 and s["g"]["legal"] == [], s["g"])
    L.put("tv", {"t": "fen", "d": {"fen": "1K6/8/6p1/3b3p/3k3P/8/6P1/8 b", "lm": "a8b8", "wc": 47, "bc": 50}}); s = u.until(lambda s: s["g"]["last"] == "a8b8"); check("a move on TV", s["g"]["board"][1] == "K" and s["g"]["run"] == "b" and s["g"]["w"] == 47000, s["g"])
    u.post("home"); u.until(lambda s: not L.streams["tv"], 4); check("leaving ends the stream", not L.streams["tv"], L.streams)
    u.login()
    u.post("ai", level=3, min=0, inc=0, color="black"); s = u.until(lambda s: s["g"]["loaded"]); check("against the computer, no clock", s["g"]["white"]["ai"] == 3 and not s["g"]["clock"] and s["g"]["me"] == "b" and "clock.limit" not in L.asked[[a[1] for a in L.asked].index("/api/challenge/ai")][2], s["g"])
    g = L.games["AIGAME01"]; L.reply(g, "d2d4"); u.until(lambda s: s["g"]["ply"] == 1); u.post("home"); s = u.until(lambda s: s["g"] is None and s["games"] and s["games"][0]["myTurn"]); check("it stays in the list", s["games"][0]["ai"] == 3 and s["games"][0]["name"] == "Lichess computer", s["games"])
    L.put("events", {"type": "challenge", "challenge": {"id": "CALL0001", "challenger": {"id": "kim", "name": "Kim", "rating": 1444}, "variant": {"key": "standard"}, "rated": False, "speed": "rapid", "timeControl": {"type": "clock", "show": "10+0"}}})
    s = u.until(lambda s: s["calls"]); check("a challenge arrives", s["calls"][0] == dict(rating=1444, rated=False, playable=True, id="CALL0001", name="Kim", speed="rapid", clock="10+0"), s["calls"])
    L.add(Game("CALL0001", "white", rated=False)); u.post("answer", id="CALL0001", yes=1); s = u.until(lambda s: s["g"]["loaded"]); check("accepted: the game opens", s["g"]["id"] == "CALL0001" and s["calls"] == [])
    # a known game must not be taken for the one that is looked for
    u.post("seek", min=15, inc=10, rated=0); u.until(lambda s: L.streams.get("seek")); L.put("events", None); u.until(lambda s: s["live"], 6); time.sleep(0.4); s = u.state(); check("an old game is not opened during a search", s["g"] is None and s["seek"], s["g"])
    u.post("seek/stop"); u.until(lambda s: not L.streams["seek"], 4); check("stopping ends the search at Lichess", not L.streams["seek"])
    check("quiet streams stay open", len(L.paths("tv/feed")) == 1, L.paths("tv/feed"))
    v = L.add(Game("VARIANT1", variant="crazyhouse")); u.post("open", id=v.id); s = u.until(lambda s: s["g"]["loaded"]); check("other kinds of chess are recognised", s["g"]["foreign"] and s["g"]["legal"] == [])
    u.post("set", key="confirm", value=1); u.kill(); u.start(); s = u.until(lambda s: s["user"]); check("login and setting survive a restart", s["user"]["name"] == "Tester" and s["confirm"], s)
    L.refuse["/api/stream/event"] = (401, {"error": "No such token"}); L.put("events", None); s = u.until(lambda s: not s["user"], 15); check("a code that was deleted at Lichess", "no longer" in s["loginError"], s["loginError"]); L.refuse.clear()
    u.login(); u.post("logout"); s = u.state(); check("logout", s["user"] is None and not s["saved"]); u.kill(); u.start(); check("also after a restart", not u.state()["saved"])
u.end(); finish()
