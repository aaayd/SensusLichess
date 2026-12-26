// the two pages with a keyboard: the code to log in with, and the name of a friend
import QtQuick 2.0

Item {
    id: pg
    property bool code: app.page === "code"
    property string text: code ? "lip_" : ""
    property bool half: app.tile
    function press(k) { if (k === "DEL") text = text.slice(0, -1); else if (text.length < 80) text += k }
    Head { id: head; visible: !pg.half || pg.code; title: pg.code ? "Log in with a code" : "Challenge a friend"; onBack: app.page = pg.code ? "login" : "" }

    Item {                                         // no room for the picture and the keys in the half screen
        visible: pg.half && pg.code; y: 90; width: parent.width; height: 300
        T { x: 40; width: parent.width - 80; y: 10; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter; text: "Logging in needs the full screen. It is only done once." }
        Btn { objectName: "full"; anchors.horizontalCenter: parent.horizontalCenter; y: 110; kind: "fill"; icon: "fullscreen"; label: "Full screen"; onClicked: app.fullScreenAsked() }
    }
    Item {
        visible: pg.code && !pg.half; y: 96; width: parent.width; height: 330
        Image { id: qr; x: 24; y: 0; source: "login.png"; smooth: false }
        Column {
            x: qr.width + 48; width: parent.width - x - 20; spacing: 12
            Repeater {
                model: ["1.  On your phone, log in at lichess.org first, or make a free account.", "2.  Then point the phone's camera at this picture and open the page. All is filled in: just create the code. It begins with lip_ and is shown only once.", "3.  Type it here. Large and small letters matter."]
                T { width: parent.width; font.pixelSize: 22; wrapMode: Text.Wrap; text: modelData }
            }
        }
    }
    Btn { objectName: "back2"; visible: pg.half && !pg.code; x: 10; y: 4; kind: "icon"; icon: "arrow_back"; onClicked: app.page = "" }
    Rectangle {
        id: field
        visible: !pg.half || !pg.code
        x: pg.half ? 86 : 14; y: pg.half ? 4 : pg.code ? 436 : 110; width: (pg.half ? 520 : 566) - x + 0; height: 68; radius: 12; color: "#1c1a18"; border.width: 2; border.color: "#8a857d"
        Text { x: 16; width: parent.width - 32; anchors.verticalCenter: parent.verticalCenter; textFormat: Text.PlainText; elide: Text.ElideLeft; font.family: "Courier New"; font.pixelSize: pg.code ? 28 : 30; color: pg.text === "" ? "#8a857d" : "#ffffff"; text: pg.text === "" ? "Lichess name" : pg.text + "|" }
    }
    Btn {
        objectName: "send"; visible: field.visible; x: field.x + field.width + 10; y: field.y; width: 748 - x - 14; kind: "fill"
        label: pg.code ? (app.st && app.st.loginBusy ? "Checking..." : "Log in") : "Send"; on: pg.text.length > (pg.code ? 12 : 1) && !(app.st && app.st.loginBusy)
        onClicked: {
            if (pg.code) app.send("login?token=" + encodeURIComponent(pg.text))
            else app.send("challenge?user=" + encodeURIComponent(pg.text) + "&min=" + [5, 10, 15, 30][time.chosen] + "&inc=" + [3, 0, 10, 0][time.chosen] + "&rated=0", function (r) { if (r && r.ok) app.page = "" })
        }
    }
    T { visible: pg.code && !pg.half; x: 20; y: 512; width: parent.width - 40; font.pixelSize: 21; wrapMode: Text.Wrap; maximumLineCount: 2; color: app.st && app.st.loginError !== "" ? "#ff9a90" : "#b5b1ab"
        text: app.st && app.st.loginError !== "" ? app.st.loginError : "Your Lichess password is never typed into the car. The code can be deleted on Lichess at any time." }
    Chips { id: time; visible: !pg.code; x: 14; y: pg.half ? 78 : 200; width: parent.width - 28; high: pg.half ? 52 : 66; tag: "clock"; names: ["5+3", "10+0", "15+10", "30+0"]; chosen: 1 }
    Keys_ { visible: field.visible; x: 14; width: parent.width - 28; high: pg.half ? 56 : 64; anchors.bottom: parent.bottom; anchors.bottomMargin: 8; onPress: pg.press(key) }
}
