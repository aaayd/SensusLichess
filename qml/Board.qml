// the board: shows a position, takes moves by tapping two squares or by moving the piece with the finger
import QtQuick 2.0

Item {
    id: bd
    property int sq: 82                           // the pieces come in this size: 82 or 48
    property string board: ""                     // 64 letters, a8 first
    property bool flip: false                     // black at the bottom
    property string last: ""
    property string check: ""
    property string hint: ""
    property string wanted: ""                    // a move that waits for a yes
    property var legal: []
    property int ply: 0
    property int from: -1
    property int held: -1                         // the piece under the finger
    property bool lifted: false
    property string promo: ""                     // "e7e8", while the piece is being chosen
    property bool still: false                    // the next move needs no animation: the finger has brought the piece
    signal moved(string uci)
    width: sq * 8; height: sq * 8

    function name(i) { return i < 0 ? "" : "abcdefgh".charAt(i % 8) + (8 - Math.floor(i / 8)) }
    function index(n) { return n.length < 2 ? -1 : (8 - parseInt(n.charAt(1), 10)) * 8 + "abcdefgh".indexOf(n.charAt(0)) }
    function col(i) { return flip ? 7 - i % 8 : i % 8 }
    function row(i) { return flip ? 7 - Math.floor(i / 8) : Math.floor(i / 8) }
    function under(px, py) { var c = Math.floor(px / sq), r = Math.floor(py / sq); return c < 0 || c > 7 || r < 0 || r > 7 ? -1 : flip ? (7 - r) * 8 + 7 - c : r * 8 + c }
    function picture(c) { return c === "" || c === "." ? "" : "pieces/" + (c === c.toUpperCase() ? "w" : "b") + c.toUpperCase() + "-" + sq + ".png" }
    function can(a, b) { var u = name(a) + name(b); for (var i = 0; i < legal.length; i++) if (legal[i].substring(0, 4) === u) return legal[i]; return "" }
    function starts(a) { var u = name(a); for (var i = 0; i < legal.length; i++) if (legal[i].substring(0, 2) === u) return true; return false }
    function play(a, b, brought) {
        var u = can(a, b)
        from = -1
        if (u === "") return
        still = brought
        if (u.length > 4) promo = u.substring(0, 4); else moved(u)
    }
    onLegalChanged: { if (from >= 0 && !starts(from)) from = -1; promo = ""; if (held >= 0 && !starts(held)) { held = -1; lifted = false } }
    onPlyChanged: {
        fly.stop(); flying.to_ = -1
        if (still || last.length < 4 || board.length < 64) { still = false; return }
        var a = index(last), b = index(last.substring(2, 4)), k = board.charAt(b)
        if (k === "." || k === "") return
        flying.source = picture(k); flying.to_ = b
        goX.from = col(a) * sq; goX.to = col(b) * sq; goY.from = row(a) * sq; goY.to = row(b) * sq
        fly.start()
    }

    Repeater {
        model: 64
        Rectangle {
            property string me: bd.name(index)
            property string piece: bd.board.length === 64 ? bd.board.charAt(index) : "."
            property bool light: (index + Math.floor(index / 8)) % 2 === 0
            property bool target: bd.from >= 0 && bd.can(bd.from, index) !== ""
            x: bd.col(index) * bd.sq; y: bd.row(index) * bd.sq; width: bd.sq; height: bd.sq; color: light ? "#f0d9b5" : "#b58863"
            Rectangle { anchors.fill: parent; visible: bd.last.length >= 4 && (bd.last.substring(0, 2) === parent.me || bd.last.substring(2, 4) === parent.me); color: "#699bc700" }
            Rectangle { anchors.fill: parent; visible: bd.from === index || bd.hint === parent.me; color: bd.hint === parent.me ? "#903692e7" : "#80208530" }
            Rectangle { anchors.fill: parent; visible: bd.wanted.length >= 4 && (bd.wanted.substring(0, 2) === parent.me || bd.wanted.substring(2, 4) === parent.me); color: "#903692e7" }
            Rectangle { anchors.centerIn: parent; width: bd.sq * 0.94; height: width; radius: width / 2; visible: bd.check === parent.me; color: "#c0e02020" }
            Text { visible: bd.sq > 60 && bd.col(index) === 0; x: 4; y: 2; text: 8 - Math.floor(index / 8); font.pixelSize: 16; font.bold: true; color: parent.light ? "#b58863" : "#f0d9b5" }
            Text { visible: bd.sq > 60 && bd.row(index) === 7; anchors.right: parent.right; anchors.rightMargin: 5; anchors.bottom: parent.bottom; anchors.bottomMargin: 1; text: "abcdefgh".charAt(index % 8); font.pixelSize: 16; font.bold: true; color: parent.light ? "#b58863" : "#f0d9b5" }
            Image { visible: flying.to_ !== index; opacity: bd.lifted && bd.held === index ? 0.35 : 1; source: bd.picture(parent.piece) }
            Rectangle { visible: parent.target && parent.piece === "."; anchors.centerIn: parent; width: bd.sq * 0.32; height: width; radius: width / 2; color: "#80208530" }
            Rectangle { visible: parent.target && parent.piece !== "."; anchors.fill: parent; color: "transparent"; border.width: Math.round(bd.sq * 0.08); border.color: "#a0208530" }
        }
    }
    Image {
        id: flying
        property int to_: -1
        visible: to_ >= 0
        ParallelAnimation {
            id: fly
            NumberAnimation { id: goX; target: flying; property: "x"; duration: 160; easing.type: Easing.OutQuad }
            NumberAnimation { id: goY; target: flying; property: "y"; duration: 160; easing.type: Easing.OutQuad }
            onStopped: flying.to_ = -1
        }
    }
    MouseArea {
        id: finger
        objectName: "board"
        property real x0: 0
        property real y0: 0
        property bool again: false                // the square was chosen already
        anchors.fill: parent; preventStealing: true
        onPressed: {
            var s = bd.under(mouse.x, mouse.y)
            x0 = mouse.x; y0 = mouse.y; again = false; bd.lifted = false; bd.held = -1
            if (s < 0) return
            if (bd.from >= 0 && bd.from !== s && bd.can(bd.from, s) !== "") { bd.play(bd.from, s, false); return }
            if (bd.starts(s)) { again = bd.from === s; bd.from = s; bd.held = s } else bd.from = -1
        }
        onPositionChanged: if (bd.held >= 0 && !bd.lifted && Math.abs(mouse.x - x0) + Math.abs(mouse.y - y0) > 16) bd.lifted = true
        onReleased: {
            var a = bd.held, up = bd.lifted, s = bd.under(mouse.x, mouse.y)
            bd.held = -1; bd.lifted = false
            if (a < 0) return
            if (up && s !== a) { if (bd.can(a, s) !== "") bd.play(a, s, true); else bd.from = -1 }
            else if (!up && again) bd.from = -1
        }
        onCanceled: { bd.held = -1; bd.lifted = false }
    }
    Image {                                       // above the finger, so that one sees it
        visible: bd.lifted && bd.held >= 0
        source: bd.held >= 0 ? bd.picture(bd.board.charAt(bd.held)) : ""
        x: finger.mouseX - bd.sq / 2; y: finger.mouseY - bd.sq * 0.75
    }
    Rectangle {
        visible: bd.promo !== ""; anchors.fill: parent; color: "#a0000000"
        MouseArea { anchors.fill: parent; onClicked: { bd.promo = ""; bd.still = false } }
        Row {
            anchors.centerIn: parent; spacing: 10
            Repeater {
                model: ["q", "n", "r", "b"]
                Rectangle {
                    width: bd.sq + 20; height: bd.sq + 20; radius: 14; color: pick.pressed ? "#ffffff" : "#e8dfd0"
                    Image { anchors.centerIn: parent; source: bd.promo === "" ? "" : bd.picture(bd.promo.charAt(3) === "8" ? modelData.toUpperCase() : modelData) }
                    MouseArea { id: pick; objectName: "promo:" + modelData; anchors.fill: parent; onClicked: { var u = bd.promo + modelData; bd.promo = ""; bd.moved(u) } }
                }
            }
        }
    }
}
