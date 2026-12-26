#!/usr/bin/env python3
"""Makes the app's pictures; the results are kept, so this is only needed to change them.
  python tools/make-pictures.py <folder with lila's public/piece/cburnett/*.svg>      needs PySide6 and segno
qml/pieces/<wK>-<82|48|24>.png in exactly the sizes they are shown (the unit's Qt has no mipmaps), qml/login.png the QR code
of the page that makes a code. The app's icon: make-icons.py"""
import os
import sys
import segno
from PySide6.QtCore import QRectF, Qt
from PySide6.QtGui import QColor, QGuiApplication, QImage, QPainter
from PySide6.QtSvg import QSvgRenderer
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
URL = "https://lichess.org/account/oauth/token/create?scopes%5B%5D=board:play&scopes%5B%5D=challenge:read&scopes%5B%5D=challenge:write&scopes%5B%5D=puzzle:read&description=Car"
app = QGuiApplication(["x", "-platform", "offscreen"])


def draw(svg, size, canvas=None, back=None):
    canvas = canvas or size
    im = QImage(canvas, canvas, QImage.Format.Format_ARGB32_Premultiplied); im.fill(Qt.GlobalColor.transparent)
    p = QPainter(im); p.setRenderHint(QPainter.RenderHint.Antialiasing)
    o = (canvas - size) / 2
    if back:
        p.setBrush(QColor(back)); p.setPen(Qt.PenStyle.NoPen); p.drawRoundedRect(QRectF(o, o, size, size), size * .2, size * .2)
        o += size * .08; size *= .84
    QSvgRenderer(svg).render(p, QRectF(o, o, size, size)); p.end()
    return im


for c in "wb":
    for k in "KQRBNP":
        for s in (82, 48, 24):
            draw(os.path.join(sys.argv[1], c + k + ".svg"), s).save(os.path.join(HERE, "qml", "pieces", "%s%s-%d.png" % (c, k, s)))
segno.make(URL, error="m", micro=False).save(os.path.join(HERE, "qml", "login.png"), scale=5, border=3)
