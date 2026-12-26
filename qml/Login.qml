// logging in with the phone: a picture to scan, and nothing to type
import QtQuick 2.0

Item {
    id: pg
    property bool half: app.tile
    property var s: app.st ? app.st.signin : null
    property string mode: s ? s.state : ""
    property int dot: half ? 5 : 7
    property string code: s ? s.qr : ""
    property var runs: []                          // the dark parts, as [x, y, length]
    onCodeChanged: {
        var out = [], n = s ? s.size : 0
        for (var y = 0; y < n; y++) for (var x = 0; x < n; x++) if (code.charAt(y * n + x) === "1") { var a = x; while (x + 1 < n && code.charAt(y * n + x + 1) === "1") x++; out.push([a, y, x - a + 1]) }
        runs = out
    }
    Component.onCompleted: app.send("signin")
    Component.onDestruction: app.send("signin/stop")
    Head { id: head; title: "Log in to Lichess"; onBack: app.page = "" }

    Rectangle {
        id: pic
        objectName: "qr"
        x: pg.half ? 20 : (parent.width - width) / 2; y: head.height + (pg.half ? 2 : 14); width: ((pg.s ? pg.s.size : 45) + 8) * pg.dot; height: width; color: "#ffffff"; radius: 6
        Repeater { model: pg.runs; Rectangle { x: (modelData[0] + 4) * pg.dot; y: (modelData[1] + 4) * pg.dot; width: modelData[2] * pg.dot; height: pg.dot; color: "#000000" } }
        Rectangle { anchors.fill: parent; radius: 6; color: "#e8262421"; visible: pg.mode !== "wait"
            T { anchors.centerIn: parent; width: parent.width - 30; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: pg.mode === "failed" ? pg.s.why : pg.mode === "check" ? "Logging in..." : "One moment..." } }
    }
    Column {
        x: pg.half ? pic.x + pic.width + 22 : 40; y: pg.half ? pic.y : pic.y + pic.height + 22; width: parent.width - x - (pg.half ? 16 : 40); spacing: pg.half ? 8 : 12
        Repeater {
            model: ["1.  Scan the picture with your phone's camera.", "2.  Log in to Lichess on the phone and allow the app.", "3.  That is all: the car logs in by itself."]
            T { width: parent.width; font.pixelSize: pg.half ? 22 : 25; wrapMode: Text.Wrap; text: modelData }
        }
        T { width: parent.width; font.pixelSize: 20; wrapMode: Text.Wrap; color: pg.mode === "wait" && pg.s.why !== "" ? "#ff9a90" : "#b5b1ab"; text: pg.mode === "wait" && pg.s.why !== "" ? pg.s.why : "Your password is typed on the phone only, never in the car." }
        Btn { objectName: "newqr"; visible: pg.mode === "failed"; kind: "fill"; label: "New picture"; onClicked: app.send("signin") }
        Btn { objectName: "typecode"; visible: !pg.half && pg.mode !== "failed"; label: "Type a code instead"; onClicked: app.page = "code" }
    }
}
