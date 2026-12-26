#!/usr/bin/env python3
"""The real screens in front of the real service and the stand-in for Lichess, used by tapping.  python tests/test_screens.py [half|full]
Pictures of all pages: build/look/*.png"""
import os
import sys
from harness import HERE, TOKEN, Game, Lichess, Unit, check, finish, scan
from screenkit import Screen, lacking

half = "half" in sys.argv
tag = "half" if half else "full"
out = os.path.join(HERE, "build", "look"); os.makedirs(out, exist_ok=True)
L = Lichess(); u = Unit(L); s = Screen(u, half, out)
pic = lambda n: s.picture(n + "-" + tag)
def fits(n):
    pic(n); check("%s: nothing sticks out" % n, not s.narrow(), s.narrow())
    if n in ("game", "game-car", "offer", "puzzle", "tv"): check("%s: no button covers anything" % n, not s.covered(), s.covered())
if not half: check("nothing the unit's Qt 5.1 lacks", not lacking(), lacking())
if "two" in sys.argv:                                    # two people at this screen
    G = lambda: u.state()["g"]; bd = lambda: s.board().parentItem(); black = lambda: bd().property("flip"); lit = lambda: s.find("rotate").property("lit")
    s.until(lambda: s.find("do:two")); check("1v1 is on the start page, without a login", s.says("1v1")); s.tap("do:two"); fits("two-setup"); check("it says what it is", s.says("one plays White and one plays Black")); s.tap("each:5+3"); s.tap("start2"); s.until(lambda: s.find("board") and s.says("White to move")); s.wait(.3)
    check("White is at the bottom", not black() and lit()); fits("two"); check("no button covers anything", not s.covered(), s.covered())
    s.square("e2"); s.square("e4"); s.until(lambda: G()["ply"] == 1); check("the move is seen before the board turns", not black()); s.until(black, 4); s.wait(.4); check("then it turns to Black", black() and s.says("Black to move") and bd().property("opacity") > .99); fits("two-black")
    s.pull("e7", "e5"); s.until(lambda: G()["ply"] == 2); s.until(lambda: not black(), 4); s.wait(.4); check("Black moves with the finger, and it turns back", G()["last"] == "e7e5" and not black()); s.until(lambda: G()["run"] == "w", 3); check("the clock runs", G()["run"] == "w")
    s.tap("rotate"); s.until(lambda: not u.state()["rotate"]); s.wait(.3); check("the button switches the turning off, and says so", not lit() and s.says("stays as it is")); s.square("g1"); s.square("f3"); s.until(lambda: G()["ply"] == 3); s.wait(1); check("now it stays", not black()); s.square("b8"); s.square("c6"); s.until(lambda: G()["ply"] == 4); check("and Black can still move", G()["last"] == "b8c6"); s.wait(.4)
    s.tap("menu"); s.tap("flip"); s.wait(.3); check("turned by hand", black()); s.tap("rotate"); s.until(lambda: u.state()["rotate"]); s.wait(1); check("switched on again, whoever is to move is at the bottom", lit() and not black()); s.square("f1"); s.square("b5"); s.until(black, 4); s.wait(.4); check("and it turns again", black())
    s.tap("menu"); s.wait(.2); fits("two-menu"); check("the menu speaks of both", s.says("Black resigns") and s.says("Agree on a draw") and not s.find("flip")); s.tap("askback"); s.until(lambda: G()["ply"] == 4); s.until(lambda: not black(), 4); s.wait(.4); check("a move taken back turns it back", not black())
    for a, b in (("f1", "b5"), ("a7", "a6")): s.square(a); s.square(b); s.wait(1)
    check("quick taps right after a move are safe", G()["ply"] == 6 and not black(), G()["ply"])
    p = s.at("b5"); from PySide6.QtTest import QTest; from PySide6.QtCore import Qt
    s.square("b5"); s.square("c6"); s.until(lambda: G()["ply"] == 7); QTest.mousePress(s.view, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, s.at("d7")); s.wait(1); check("the board waits while a finger holds a piece", not black() and bd().property("held") >= 0); QTest.mouseRelease(s.view, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, s.at("d7")); s.until(black, 4); s.wait(.4); check("and turns when it is let go", black())
    if bd().property("from") < 0: s.square("d7")
    s.square("c6"); s.until(lambda: G()["ply"] == 8); s.wait(1); check("the piece that was chosen can still take", G()["last"] == "d7c6", G()["last"])
    s.tap("older"); s.wait(.3); check("looking back", s.says("Bxc6") or half); s.tap("newer"); s.tap("leave"); s.until(lambda: s.find("game:0")); fits("two-kept"); check("the game is kept", s.says("Two people at this screen") and s.says("White to move")); s.tap("game:0"); s.until(lambda: s.find("menu")); s.wait(.3); check("and opened again", G()["ply"] == 8 and not black())
    s.tap("menu"); s.tap("askdraw"); check("a draw needs two taps", not G()["over"] and s.says("both agree")); s.tap("askdraw"); s.until(lambda: s.says("Both agreed")); check("agreed", G()["status"] == "agreed" and s.says("Draw")); fits("two-over"); s.tap("again"); s.until(lambda: G()["ply"] == 0 and not G()["over"]); s.wait(1)
    for a, b in (("f2", "f3"), ("e7", "e5"), ("g2", "g4"), ("d8", "h4")): s.square(a); s.square(b); s.wait(1)
    check("the winner by colour", s.says("Black won") and s.says("Checkmate"), s.texts()[-12:]); pic("two-mate"); s.tap("home"); s.until(lambda: s.find("do:two"))
    u.post("set", key="confirm", value=1); s.tap("do:two"); s.tap("each:No clock"); s.tap("rotate:No"); s.until(lambda: not u.state()["rotate"]); s.tap("start2"); s.until(lambda: s.find("board")); s.wait(.3); s.square("e2"); s.square("e4"); s.wait(.2); check("the setting to ask first holds here too", s.says("Play e2 - e4?") and G()["ply"] == 0); s.tap("yes"); s.until(lambda: G()["ply"] == 1); s.wait(.8); check("no turning when chosen so at the start", not black())
    # a new queen, chosen from the four
    for m in "a7a5 e4e5 d7d5 e5d6 a5a4 d6c7 a4a3".split(): u.post("move", uci=m)
    s.until(lambda: bd().property("ply") == 8); s.wait(.4); s.square("c7"); s.square("b8"); s.wait(.2); s.tap("promo:q"); s.tap("yes"); s.until(lambda: G()["ply"] == 9); check("a pawn becomes a queen", G()["last"] == "c7b8q", G()["last"])
    check("nothing went online", not L.asked, L.asked); check("no complaints from Qt", not s.warnings, s.warnings[:5]); s.view.close(); u.end(); finish()
s.until(lambda: s.find("do:play")); fits("start")
check("the online computer asks for the login first", s.says("Online") and s.says("Log in first")); s.tap("do:local"); fits("computer-car"); check("it says whose computer it is", s.says("Offline computer") and s.says("own computer")); s.tap("level:1"); s.tap("side:White"); s.tap("start"); s.until(lambda: s.find("board") and s.says("Offline computer") and s.says("evel 1")); s.wait(.3)
s.square("e2"); s.square("e4"); s.until(lambda: u.state()["g"]["ply"] == 2 and s.board().parentItem().property("ply") == 2); s.wait(.3); check("the computer in the car answers, without login or internet", u.state()["g"]["ply"] == 2 and not L.asked, L.asked)
fits("game-car"); s.tap("menu"); s.wait(.2); pic("menu-car"); s.tap("askback"); s.until(lambda: u.state()["g"]["ply"] == 0); check("a move is taken back at once", u.state()["g"]["ply"] == 0 and s.says("Your move"))
s.tap("leave"); s.until(lambda: s.find("game:0")); check("the game is kept", s.says("Offline computer, level 1") and s.says("no internet")); s.tap("game:0"); s.until(lambda: s.find("menu")); s.tap("menu"); s.tap("abort"); s.until(lambda: s.says("Game cancelled")); s.tap("home"); s.until(lambda: s.find("do:play"))
def seen():                                              # the picture as it stands on the screen, read as a phone would
    import cv2, numpy
    m = s.view.grabWindow().convertToFormat(s.view.grabWindow().Format.Format_Grayscale8); a = numpy.frombuffer(m.constBits(), numpy.uint8).reshape(m.height(), m.bytesPerLine()); return cv2.QRCodeDetector().detectAndDecode(a)[0]
s.tap("do:play"); check("playing asks for the login", s.says("Log in to Lichess")); s.until(lambda: u.state()["signin"] and s.find("qr").isVisible() and not s.says("One moment")); s.wait(.3); fits("signin")
page, ch, box = scan(u.state()); check("the picture on the screen can be scanned", seen() == page + "#" + ch + box, seen()[:60])
L.boxes[box] = ["denied"]; s.until(lambda: s.find("newqr")); check("it says when it was not allowed", s.says("not allowed")); fits("signin-failed"); s.tap("newqr"); s.until(lambda: not s.find("newqr"))
if half:
    page, ch, box = scan(u.state()); L.logins["liu_Screen123456"] = ch; L.boxes[box] = ["code liu_Screen123456"]; s.until(lambda: s.says("Welcome")); check("logged in by phone, in the half screen", s.says("Tester") and s.find("do:play") is not None, s.texts()[:12]); u.post("logout"); s.until(lambda: s.find("login")); s.tap("login")
else: s.tap("typecode")
if half:
    u.login(); s.until(lambda: s.find("do:play") and s.says("Tester"))
else:
    s.type("X"); s.tap("key:DEL"); s.tap("key:UP"); s.type(TOKEN[4:]); fits("login"); check("the typed code", s.says(TOKEN), s.texts()[:12]); s.tap("send"); s.until(lambda: s.says("Welcome")); check("logged in by typing", s.says("Tester") and s.says("Rapid 1512"), s.texts()[:12])
s.wait(0.3); fits("home")
s.tap("do:ai"); fits("computer"); check("and here Lichess", s.says("Online computer") and s.says("computer of Lichess")); s.tap("level:5"); s.tap("clock:10+0"); s.tap("side:White"); s.tap("start"); s.until(lambda: s.find("board") and u.state()["g"]["loaded"]); g = L.games["AIGAME01"]
a = [x for x in L.asked if x[1] == "/api/challenge/ai"][-1][2]; check("a game against the computer", "level=5" in a and "clock.limit=600" in a and "color=white" in a, a); s.wait(.4); check("the name says so too", s.says("Lichess computer") and s.says("evel 5"), s.texts()[:12])
s.square("e2"); s.wait(.1); pic("chosen"); s.square("e4"); s.until(lambda: g.moves == ["e2e4"]); check("two taps make a move", g.moves == ["e2e4"], g.moves)
L.reply(g, "d7d5"); s.until(lambda: u.state()["g"]["ply"] == 2 and s.board().parentItem().property("ply") == 2); s.wait(.3)
s.pull("e4", "d5"); s.until(lambda: len(g.moves) == 3); check("or the finger moves the piece", g.moves[-1] == "e4d5" and s.held, g.moves)
L.reply(g, "d8d5"); s.until(lambda: s.board().parentItem().property("ply") == 4); s.wait(.3); s.square("b1"); s.square("b8"); s.square("h5"); s.wait(.2); check("impossible squares do nothing", len(g.moves) == 4, g.moves)
fits("game")
s.tap("older"); s.wait(.3); check("an earlier position is shown and cannot be played", s.board().parentItem().property("ply") == 3 and s.board().parentItem().property("last") == "e4d5"); s.tap("newer"); s.wait(.2)
s.tap("menu"); fits("menu"); s.tap("askdraw"); s.until(lambda: L.paths("draw/yes")); check("a draw is offered", L.paths("draw/yes"))
g.extra = {"btakeback": True}; L.tell(g); s.until(lambda: s.find("yes")); fits("offer"); s.tap("no"); s.until(lambda: L.paths("takeback/no")); check("an offer is answered", L.paths("takeback/no")); g.extra = {}; L.tell(g); s.wait(.4)
u.post("set", key="confirm", value=1); s.wait(.5); s.square("b1"); s.square("c3"); s.wait(.3); check("asks before the move is sent", len(g.moves) == 4 and s.says("b1 - c3"), g.moves); s.tap("yes"); s.until(lambda: len(g.moves) == 5); check("then sends it", g.moves[-1] == "b1c3"); u.post("set", key="confirm", value=0)
s.tap("menu"); s.tap("resign"); check("resigning needs a second tap", not L.paths("/resign")); s.tap("resign"); s.until(lambda: s.says("You lost")); check("the result", s.says("You lost") and s.says("White resigned"), s.texts()); fits("over"); s.tap("home")
s.until(lambda: s.find("do:play"))
# a pawn that becomes something, black at the bottom, clocks
g = L.add(Game("PROMO001", "black", {"id": "longname", "name": "AVeryLongLichessName20", "title": "GM", "rating": 2888}, fen="4k3/8/8/8/8/8/p7/4K3 w - - 0 1")); g.t = [599000, 14300]; g.moves = ["e1e2", "e8e7", "e2e3"]
s.until(lambda: s.find("game:0")); s.wait(.3); pic("list"); s.tap("game:0"); s.until(lambda: u.state()["g"] and u.state()["g"]["loaded"]); s.wait(.5); check("black sits below", s.board().parentItem().property("flip") is True); check("the clock runs with tenths", any(t.startswith("0:1") and "." in t for t in s.texts()), s.texts())
s.square("a2"); s.square("a1"); s.wait(.2); fits("promotion"); s.tap("promo:n"); s.until(lambda: len(g.moves) == 4); check("promotion", g.moves[-1] == "a2a1n", g.moves); L.end(g, "draw", None, -3); s.until(lambda: s.says("Draw")); check("draw with the rating", s.says("rating -3"), s.texts()); s.tap("home")
# search, challenge
s.tap("do:play"); fits("play"); s.tap("rated:Rated"); s.tap("time:15+10"); s.until(lambda: s.says("Looking for")); fits("search"); check("the search", "rated=true&time=15&increment=10" in L.asked[-1][2] or any("time=15&increment=10" in x[2] for x in L.asked)); s.tap("stop"); s.until(lambda: not s.says("Looking for")); check("is stopped", not s.says("Looking for"))
L.put("events", {"type": "challenge", "challenge": {"id": "CALL0001", "challenger": {"id": "kim", "name": "Kim", "rating": 1444}, "variant": {"key": "standard"}, "rated": False, "speed": "rapid", "timeControl": {"type": "clock", "show": "10+0"}}}); s.until(lambda: s.find("decline:0")); fits("challenge"); s.tap("decline:0"); s.until(lambda: L.paths("decline")); check("a challenge is declined", L.paths("CALL0001/decline"))
s.tap("do:friend"); s.type("kim_1"); fits("friend"); s.tap("send"); s.until(lambda: s.says("Waiting for kim_1")); check("a friend is challenged", s.says("Waiting for kim_1") and L.paths("/challenge/kim_1"), s.texts()); s.tap("stop"); s.wait(.3)
L.puzzle = {"game": {"pgn": ""}, "puzzle": {"id": "btdRy", "rating": 1318, "solution": ["g4g3", "h2g3", "h3e6"], "themes": ["endgame"], "fen": "7k/pp4p1/4Q2B/7p/3P2r1/2P3Pq/7P/5RK1 b - - 1 1", "lastMove": "f4h6"}}
s.tap("do:puzzle"); s.until(lambda: s.says("Best move for Black")); s.square("h3"); s.square("h4"); s.until(lambda: s.says("Not that one")); check("a wrong move in a puzzle", s.says("Not that one")); s.tap("hint"); s.wait(.3); fits("puzzle"); s.square("g4"); s.square("g3"); s.until(lambda: u.state()["g"]["ply"] == 2); s.wait(.5); s.square("h3"); s.square("e6"); s.until(lambda: s.says("Solved")); check("the puzzle is solved", s.says("Solved"), s.texts()); s.tap("leave")
L.tv = [{"t": "featured", "d": {"id": "TVTVTV01", "orientation": "white", "players": [{"color": "white", "user": {"name": "Anna", "title": "GM"}, "rating": 2922, "seconds": 55}, {"color": "black", "user": {"name": "Ben"}, "rating": 2965, "seconds": 3700}], "fen": "r2qkb1r/1b1n1ppp/p2p1n2/3P4/1pB2P2/1P6/PBPQ2PP/1K2R1NR b kq - 4 14"}}]
s.tap("do:tv"); s.until(lambda: s.says("Lichess TV") and s.says("GM Anna")); s.wait(.3); fits("tv"); check("TV", s.says("GM Anna")); s.tap("leave"); s.tap("settings"); fits("settings"); s.tap("confirm:Yes"); s.until(lambda: u.state()["confirm"]); check("a setting", u.state()["confirm"]); s.tap("back"); s.wait(.3)
check("no complaints from Qt", not s.warnings, s.warnings[:5])
s.view.close(); u.end(); finish()
