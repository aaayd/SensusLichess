// against somebody, against the computer, or two people at this screen
import QtQuick 2.0

Item {
    id: pg
    property bool far: app.page === "ai"           // the computer on Lichess
    property bool ai: far || app.page === "local"
    property bool both: app.page === "two"
    Head { id: head; title: pg.both ? "1v1" : pg.far ? "Online computer" : pg.ai ? "Offline computer" : "Play online"; onBack: app.page = "" }
    Flickable {
        y: head.height; width: parent.width; height: parent.height - y; clip: true; boundsBehavior: Flickable.StopAtBounds
        contentWidth: width; contentHeight: (pg.both ? three.height : pg.ai ? two.height : one.height) + 20; flickableDirection: Flickable.VerticalFlick
        Column {
            id: one
            visible: !pg.ai && !pg.both; x: 14; width: parent.width - 28; spacing: 14
            Chips { width: parent.width; tag: "rated"; names: ["Casual", "Rated"]; chosen: app.rated ? 1 : 0; onChosenChanged: app.rated = chosen === 1 }
            Flow {
                id: times
                width: parent.width; spacing: 10
                property int w: Math.floor((width - 20) / 3)
                Repeater {
                    model: [[10, 0], [10, 5], [15, 10], [30, 0], [30, 20], [60, 30]]
                    Rectangle {
                        width: times.w; height: app.tile ? 100 : 130; radius: 16; color: tap.pressed ? "#5c5852" : "#3a3734"
                        T { anchors.horizontalCenter: parent.horizontalCenter; y: app.tile ? 14 : 24; font.pixelSize: 38; font.bold: true; text: modelData[0] + "+" + modelData[1] }
                        T { anchors.horizontalCenter: parent.horizontalCenter; y: app.tile ? 62 : 78; kind: "small"; text: modelData[0] < 25 ? "Rapid" : "Classical" }
                        MouseArea { id: tap; objectName: "time:" + modelData[0] + "+" + modelData[1]; anchors.fill: parent; onClicked: app.send("seek?min=" + modelData[0] + "&inc=" + modelData[1] + "&rated=" + (app.rated ? 1 : 0), function (r) { if (r && r.ok) app.page = "" }) }
                    }
                }
            }
            T { width: parent.width; kind: "small"; wrapMode: Text.Wrap; text: "Minutes for the whole game + seconds for each move. Lichess does not let apps look for faster games. Play only while parked." }
        }
        Column {
            id: two
            visible: pg.ai; x: 14; width: parent.width - 28; spacing: 10
            T { width: parent.width; kind: "small"; wrapMode: Text.Wrap; text: pg.far ? "Stockfish, the computer of Lichess. Needs the internet and your login." : "This app's own computer. It runs in the car and needs no internet and no login." }
            T { text: "Strength" }
            Chips { id: level; width: parent.width; tag: "level"; names: ["1", "2", "3", "4", "5", "6", "7", "8"]; chosen: pg.far ? app.level : app.ownLevel; onChosenChanged: if (pg.far) app.level = chosen; else app.ownLevel = chosen }
            T { visible: pg.far; text: "Time" }
            Chips { id: time; visible: pg.far; width: parent.width; tag: "clock"; names: ["No clock", "5+3", "10+0", "15+10", "30+0"]; chosen: app.aiTime; onChosenChanged: app.aiTime = chosen }
            T { text: "You play" }
            Chips { id: side; width: parent.width; tag: "side"; names: ["White", "By chance", "Black"]; chosen: app.side; onChosenChanged: app.side = chosen }
            Btn { objectName: "start"; width: parent.width; height: 76; kind: "fill"; label: app.waiting ? "One moment..." : "Start"; on: !app.waiting
                onClicked: { var c = ["white", "random", "black"][side.chosen]; app.waiting = true; if (!pg.far) app.send("local?level=" + (level.chosen + 1) + "&color=" + c); else app.send("ai?level=" + (level.chosen + 1) + "&min=" + [0, 5, 10, 15, 30][time.chosen] + "&inc=" + [0, 3, 0, 10, 0][time.chosen] + "&color=" + c) } }
            T { width: parent.width; kind: "small"; wrapMode: Text.Wrap; text: (pg.far ? "" : "A game that is not finished is kept. ") + "The levels of the two computers are not equally strong. Play only while parked." }
        }
        Column {
            id: three
            visible: pg.both; x: 14; width: parent.width - 28; spacing: 10
            T { width: parent.width; kind: "small"; wrapMode: Text.Wrap; text: "Two people at this screen, one plays White and one plays Black. Needs no internet and no login." }
            T { text: "Time for each player" }
            Chips { id: twoTime; width: parent.width; tag: "each"; names: ["No clock", "3+2", "5+3", "10+0", "15+10", "30+0"]; chosen: app.twoTime; onChosenChanged: app.twoTime = chosen }
            T { text: "Turn the board to whoever is to move" }
            Chips { width: parent.width; tag: "rotate"; names: ["No", "Yes"]; chosen: app.st && app.st.rotate ? 1 : 0; onChosenChanged: if (app.st && app.st.rotate !== (chosen === 1)) app.send("set?key=rotate&value=" + chosen) }
            Btn { objectName: "start2"; width: parent.width; height: 76; kind: "fill"; label: app.waiting ? "One moment..." : "Start"; on: !app.waiting
                onClicked: { app.waiting = true; app.send("two?min=" + [0, 3, 5, 10, 15, 30][twoTime.chosen] + "&inc=" + [0, 2, 3, 0, 10, 0][twoTime.chosen]) } }
            T { width: parent.width; kind: "small"; wrapMode: Text.Wrap; text: "A game that is not finished is kept, and its clock stands still while the board is not on the screen. Play only while parked." }
        }
    }
}
