import QtQuick 2.0

Item {
    Head { id: head; title: "Settings"; onBack: app.page = "" }
    Flickable {
        y: head.height; width: parent.width; height: parent.height - y; clip: true; boundsBehavior: Flickable.StopAtBounds
        contentWidth: width; contentHeight: col.height + 30; flickableDirection: Flickable.VerticalFlick
        Column {
            id: col
            x: 20; width: parent.width - 40; spacing: 14
            T { text: "Ask before a move is sent" }
            Chips { width: parent.width; tag: "confirm"; names: ["No", "Yes"]; chosen: app.st && app.st.confirm ? 1 : 0; onChosenChanged: if (app.st && app.st.confirm !== (chosen === 1)) app.send("set?key=confirm&value=" + chosen) }
            T { text: "Puzzles" }
            Chips { width: parent.width; tag: "puzzles"; names: ["Easy", "Normal", "Hard"]; chosen: app.hard; onChosenChanged: app.hard = chosen }
            Btn { objectName: "logout"; visible: app.st !== null && app.st.saved; label: "Log out" + (app.st && app.st.user ? "  (" + app.st.user.name + ")" : ""); onClicked: { app.send("logout"); app.page = "" } }
            T { visible: app.st !== null && app.st.error !== ""; width: parent.width; kind: "small"; color: "#ffb8a8"; wrapMode: Text.Wrap; text: app.st ? app.st.error : "" }
            T { width: parent.width; kind: "small"; wrapMode: Text.Wrap; lineHeight: 1.15
                text: "Unofficial Lichess app " + (app.st ? app.st.version : "") + ", not made or endorsed by Lichess. Games, puzzles and TV come from lichess.org over its public interface for apps; name and logo belong to Lichess.\nIt uses the car's internet connection. The login code is kept in the car only. To make it useless, for example before you sell the car, remove the app in your preferences on lichess.org.\nPieces: Colin M.L. Burnett (BSD). Icons: Google (Apache 2.0). Play only while parked." }
        }
    }
}
