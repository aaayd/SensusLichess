// the first page: what one can do, games that are going on, challenges
import QtQuick 2.0

Item {
    id: hm
    property var u: app.st ? app.st.user : null
    property bool half: app.tile
    Item {
        id: top_
        width: parent.width; height: hm.half ? 74 : 96
        T { x: 20; y: hm.half ? 6 : 14; kind: "title"; width: parent.width - 260; text: hm.u ? hm.u.name : "Lichess" }
        T { x: 20; y: hm.half ? 44 : 54; kind: "small"; width: parent.width - 250; text: hm.u ? "Rapid " + (hm.u.rapid || "-") + "   Classical " + (hm.u.classical || "-") + "   Puzzles " + (hm.u.puzzle || "-") : app.st && app.st.saved ? "Connecting to Lichess..." : "Unofficial app, not made by Lichess" }
        Row {
            anchors.right: parent.right; anchors.rightMargin: 12; y: hm.half ? 4 : 14; spacing: 8
            Btn { objectName: "login"; visible: app.st !== null && !app.st.saved; kind: "fill"; label: "Log in"; onClicked: app.page = "login" }
            Btn { objectName: "settings"; visible: app.st !== null && (app.st.saved || !hm.half); kind: "icon"; icon: "settings"; onClicked: app.page = "settings" }
            Btn { objectName: "full"; visible: hm.half; kind: "icon"; icon: "fullscreen"; onClicked: app.fullScreenAsked() }
        }
    }
    Flickable {
        y: top_.height; width: parent.width; height: parent.height - y; clip: true; boundsBehavior: Flickable.StopAtBounds
        contentWidth: width; contentHeight: col.height + 20; flickableDirection: Flickable.VerticalFlick
        Column {
            id: col
            x: 14; width: parent.width - 28; spacing: 10
            Repeater {
                model: app.calls
                Rectangle {
                    width: col.width; height: 84; radius: 14; color: "#2c4a66"
                    T { x: 18; y: 10; kind: "head"; width: parent.width - 330; text: modelData.name + (modelData.rating ? "  " + modelData.rating : "") }
                    T { x: 18; y: 46; kind: "small"; color: "#d8e6f2"; width: parent.width - 330; text: !modelData.playable ? "This kind of game does not work here" : "Challenge: " + modelData.clock + (modelData.rated ? ", rated" : ", casual") }
                    Row { anchors.right: parent.right; anchors.rightMargin: 8; y: 8; spacing: 8
                        Btn { objectName: "accept:" + index; visible: modelData.playable; width: 140; kind: "fill"; label: "Play"; onClicked: app.send("answer?yes=1&id=" + modelData.id) }
                        Btn { objectName: "decline:" + index; width: 140; label: "Decline"; onClicked: app.send("answer?yes=0&id=" + modelData.id) } }
                }
            }
            Repeater {
                model: app.games
                Rectangle {
                    width: col.width; height: 76; radius: 14; color: go.pressed ? "#5c5852" : modelData.myTurn ? "#40582a" : "#3a3734"
                    Image { x: 14; anchors.verticalCenter: parent.verticalCenter; source: "pieces/" + (modelData.black ? "bK" : "wK") + "-48.png" }
                    T { x: 76; y: 8; kind: "head"; width: parent.width - 260; text: modelData.name + (modelData.ai ? ", level " + modelData.ai : modelData.rating ? "  " + modelData.rating : "") }
                    T { x: 76; y: 42; kind: "small"; width: parent.width - 260; text: modelData.clocked && modelData.id !== "two" ? modelData.speed : modelData.id === "two" ? "Two people at this screen" : modelData.id === "local" ? "Runs in the car, no internet" : modelData.ai ? "On Lichess, no clock" : "No clock, or days for each move" }
                    T { anchors.right: parent.right; anchors.rightMargin: 18; anchors.verticalCenter: parent.verticalCenter; font.bold: true; color: modelData.myTurn ? "#c8f08a" : "#b5b1ab"; text: modelData.id === "two" ? (modelData.black ? "Black to move" : "White to move") : modelData.myTurn ? "Your move" : "Their move" }
                    MouseArea { id: go; objectName: "game:" + index; anchors.fill: parent; onClicked: app.send("open?id=" + modelData.id) }
                }
            }
            Flow {
                id: menu
                width: parent.width; spacing: 10
                property int w: hm.half ? Math.floor((width - 20) / 3) : Math.floor((width - 10) / 2)
                Repeater {
                    model: [["Play online", "Find an opponent", "wN", "play"], ["Friend", "Challenge by name", "wQ", "friend"], ["Online computer", "Stockfish on Lichess", "bR", "ai"], ["Offline computer", "Built in, no internet", "wR", "local"], ["1v1", "Two people, one screen", "wK", "two"], ["Puzzles", "Find the best move", "wP", "puzzle"], ["Watch", "The best players, live", "bK", "tv"]]
                    Rectangle {
                        property bool open_: index > 2 || hm.u !== null
                        width: index === 6 ? menu.width : menu.w; height: hm.half ? 92 : 128; radius: 16; color: tap.pressed ? "#5c5852" : "#3a3734"; opacity: open_ ? 1 : 0.55
                        Image { x: hm.half ? 8 : 16; anchors.verticalCenter: parent.verticalCenter; source: "pieces/" + modelData[2] + (hm.half ? "-48.png" : "-82.png") }
                        T { x: hm.half ? 62 : 112; y: hm.half ? (parent.height - height) / 2 - (parent.open_ ? 0 : 12) : 32; kind: "head"; font.pixelSize: hm.half ? 22 : 26; lineHeight: 0.92; wrapMode: hm.half ? Text.WordWrap : Text.NoWrap; width: parent.width - x - 6; text: modelData[0] }
                        T { visible: !hm.half || !parent.open_; x: hm.half ? 62 : 112; y: hm.half ? 62 : 70; kind: "small"; width: parent.width - x - 6; text: parent.open_ ? modelData[1] : "Log in first" }
                        MouseArea { id: tap; objectName: "do:" + modelData[3]; anchors.fill: parent; onClicked: app.start(modelData[3], parent.open_) }
                    }
                }
            }
        }
    }
}
