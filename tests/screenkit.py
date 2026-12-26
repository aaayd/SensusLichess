"""screenkit.py - the real screens, off the screen, in front of the real service"""
import os
import re
import sys

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
os.environ.setdefault("QT_QPA_FONTDIR", r"C:\Windows\Fonts")
os.environ.setdefault("QT_LOGGING_RULES", "qt.qpa.*=false")
try:
    from PySide6.QtCore import QEventLoop, QPoint, QPointF, Qt, QTimer, QUrl
    from PySide6.QtGui import QFont, QGuiApplication
    from PySide6.QtQuick import QQuickView
    from PySide6.QtTest import QTest
except ImportError:
    print("not run: needs PySide6 (pip install PySide6-Essentials)")
    sys.exit(1)

from harness import HERE, check  # noqa: E402

QML = os.path.join(HERE, "qml")
# what the unit's Qt 5.1 lacks. Naming any of the first line stops the whole screen from loading; the second is JavaScript that came later
LACKING = re.compile(r"\bdrag\s*[.{]|\bDrag\b|\bDropArea\b|import QtQuick 2\.[1-9]|import Qt(?!Quick 2\.0)|\bCanvas\b|\bmipmap\b|\b(left|right|top|bottom)?[pP]adding:"
                     r"|=>|`|\blet\s+\w+\s*=|\bconst\s+\w|\.(includes|startsWith|endsWith|repeat|padStart|padEnd|find|findIndex|fill|entries|values)\(|Object\.(assign|values|entries)|Number\.is|Math\.(sign|trunc|log10|hypot)|\bfor\s*\([^;)]* of ")


def lacking():
    out = []
    for f in sorted(os.listdir(QML)):
        if f.endswith((".qml", ".js")):
            for n, line in enumerate(open(os.path.join(QML, f), encoding="utf-8"), 1):
                m = LACKING.search(re.sub(r'"(\\.|[^"\\])*"', '""', line if "import" in line else line.split("//")[0]))
                if m:
                    out.append("%s:%d %s" % (f, n, m.group(0)))
    return out


class Screen:
    def __init__(self, unit, tile=False, pictures=None):
        self.app = QGuiApplication.instance() or QGuiApplication([])
        self.app.setFont(QFont("Segoe UI"))      # a plain font, about as wide as the unit's; without this it is the first in the folder
        self.warnings, self.pictures = [], pictures
        self.view = QQuickView()
        self.view.engine().warnings.connect(lambda w: self.warnings.extend(x.toString() for x in w))
        self.view.setSource(QUrl.fromLocalFile(os.path.join(QML, "main.qml")))
        if self.view.errors():
            raise SystemExit("\n".join(e.toString() for e in self.view.errors()))
        self.plane = self.view.rootObject()
        self.core = [c for c in self.plane.childItems() if c.property("base") is not None][0]
        self.core.setProperty("base", "http://127.0.0.1:%d/api/" % unit.port)
        self.place(tile)
        self.view.show()

    def place(self, tile):
        """where the unit puts the app: its place on the home screen, or full screen"""
        for k, v in dict(safeX=10, safeY=84, safeWidth=748, safeHeight=576 if tile else 856, touchY=263 if tile else 84, layoutState=3 if tile else 4).items():
            self.plane.setProperty(k, v)

    def wait(self, s):
        loop = QEventLoop()
        QTimer.singleShot(int(s * 1000), loop.quit)
        loop.exec()

    def until(self, what, seconds=15):
        for _ in range(int(seconds * 10)):
            if what():
                return True
            self.wait(0.1)
        return bool(what())

    def items(self, root=None):
        todo = [root or self.plane]
        while todo:
            i = todo.pop()
            if i.isVisible() and i.opacity() > 0:
                yield i
                todo += i.childItems()

    def find(self, name):
        """the item with this objectName or label, the topmost of them"""
        got = [i for i in self.items() if i.objectName() == name or i.property("label") == name]
        return got[0] if got else None

    def texts(self):
        return [i.property("text") for i in self.items() if isinstance(i.property("text"), str) and i.property("font") is not None]

    def says(self, words):
        return any(words in t for t in self.texts())

    def spot(self, i, dx=None):
        p = i.mapToScene(QPointF(i.width() / 2 if dx is None else dx, i.height() / 2))
        return QPoint(int(p.x()), int(p.y()))

    def tap(self, name, pause=0.35, seconds=6):
        self.until(lambda: self.find(name), seconds)
        i = self.find(name)
        if not i:
            check("there is something to tap: " + name, False, self.texts()[:60])
            return False
        self.show(i)
        for _ in range(20):                      # a window that has just opened puts its buttons in place in the next picture
            p = self.spot(i); self.wait(0.03); i = self.find(name) or i
            if self.spot(i) == p: break
        QTest.mouseClick(self.view, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, self.spot(i))
        self.wait(pause)
        return True

    def show(self, i):
        """scrolls the list or page around an item so that it can be tapped, as a finger would"""
        f = i.parentItem()
        while f and f.property("contentY") is None:
            f = f.parentItem()
        if not f or f.metaObject().className().startswith("Scroll"):
            return
        y = i.mapToItem(f, QPointF(0, i.height() / 2)).y()
        if y < 40 or y > f.height() - 60:
            most = max(0, f.property("contentHeight") - f.height())
            f.setProperty("contentY", max(f.property("originY") or 0, min(most + (f.property("originY") or 0), f.property("contentY") + y - f.height() / 2)))
            self.wait(0.1)

    def type(self, text):
        big = False
        for c in text:
            if c.isalpha() and c.isupper() != big: self.tap("key:UP", 0.02); big = not big
            self.tap("key:" + c.lower(), 0.02)

    def board(self): return self.find("board")
    def at(self, square):
        b = self.board(); n = b.width() / 8; c, r = "abcdefgh".index(square[0]), 8 - int(square[1])
        if b.parentItem().property("flip"): c, r = 7 - c, 7 - r
        p = b.mapToScene(QPointF((c + .5) * n, (r + .5) * n)); return QPoint(int(p.x()), int(p.y()))
    def square(self, name): QTest.mouseClick(self.view, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, self.at(name)); self.wait(0.05)
    def pull(self, a, b):
        p, q = self.at(a), self.at(b)
        QTest.mousePress(self.view, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, p)
        for i in range(1, 7): QTest.mouseMove(self.view, p + (q - p) * i / 6); self.wait(0.02)
        self.held = self.board().parentItem().property("lifted")
        QTest.mouseRelease(self.view, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, q); self.wait(0.05)

    def picture(self, name):
        if self.pictures:
            self.wait(0.3)
            self.view.grabWindow().copy(10, 84, 748, self.plane.property("safeHeight")).save(os.path.join(self.pictures, name + ".png"))

    def covered(self):
        """buttons that lie over the board, a player's bar or each other, or outside the app's place (not in the menu, which is meant to)"""
        box = lambda i: (lambda p: (p.x(), p.y(), p.x() + i.width(), p.y() + i.height()))(i.mapToScene(QPointF(0, 0)))
        its = [i for i in self.items() if i.objectName() in ("board", "bar:above", "bar:below") or (i.property("kind") in ("icon", "soft", "fill", "bad") and i.objectName())]
        b, out = [(i.objectName(), box(i)) for i in its], []
        for n, (a, p) in enumerate(b):
            if p[3] > 84 + self.plane.property("safeHeight") + .5 or p[2] > 758.5: out.append(a + " outside")
            for c, q in b[n + 1:]:
                if min(p[2], q[2]) - max(p[0], q[0]) > .5 and min(p[3], q[3]) - max(p[1], q[1]) > .5: out.append(a + " and " + c)
        return out

    def narrow(self):
        """texts that are cut off, although nothing was to be cut, or that stand outside the screen"""
        out = []
        for i in self.items():
            t = i.property("text")
            if not t or i.property("font") is None or i.width() <= 0:
                continue
            p = i.mapToScene(QPointF(0, 0))
            if p.x() < 8 or p.x() + min(i.width(), i.property("contentWidth") or 0) > 762:
                f = i.parentItem()
                while f and f.property("contentX") is None:
                    f = f.parentItem()
                if not f:
                    out.append(t[:50])
        return out
