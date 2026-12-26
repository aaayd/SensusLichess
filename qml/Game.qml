// the board with everything around it: a game, a puzzle, or Lichess TV; for full screen (748 x 856) and half (748 x 397)
import QtQuick 2.0

Item {
    id: gm
    property var g: app.g
    property bool half: app.tile
    property bool play: g !== null && g.kind === "play"
    property bool tv: g !== null && g.kind === "tv"
    property bool puz: g !== null && g.kind === "puzzle"
    property bool mine: g !== null && g.me !== ""
    property bool two: g !== null && g.two               // two people at this screen
    property bool auto_: two && app.st !== null && app.st.rotate       // the board turns to whoever is to move
    property bool goal: two && g.below === "b"    // black is to be at the bottom; the board follows when the move has been seen
    property bool shown: false
    property bool flip: g !== null && (two ? shown : g.below === "b") !== turned
    property bool turned: false
    property var old: null                        // an earlier position that is looked at
    property int ply: g ? g.ply : 0
    property int seen: old ? old.ply : ply
    property string asked: ""                     // a move that waits for a yes
    property bool menu: false
    property bool sure: false                     // resign was pressed once
    property bool sureDraw: false                 // and "draw", with two people
    property bool done: g !== null && g.over
    onDoneChanged: { asked = ""; if (!done) closed = false }      // "again" keeps the id, and its result is to be shown too
    onGoalChanged: if (goal !== shown) soon.restart()
    Component.onCompleted: shown = goal
    property bool closed: false                   // the result was put away
    property string id_: g ? g.kind + g.id : ""
    onId_Changed: { old = null; asked = ""; menu = false; closed = false; turned = false; shown = goal }
    onPlyChanged: { old = null; asked = "" }
    onMenuChanged: { sure = false; sureDraw = false }

    function look(n) {
        if (n >= ply) { old = null; return }
        app.request("GET", "at?ply=" + Math.max(0, n), function (r) { if (r) gm.old = r })
    }
    function want(u) { if (app.st.confirm && play) asked = u; else app.send("move?uci=" + u) }
    function moveText(n) { return !g || n < 1 || n > g.san.length ? "Start" : Math.floor((n + 1) / 2) + (n % 2 ? ". " : "... ") + g.san[n - 1] }
    function moves() { var t = "", n = g ? g.san.length : 0; for (var i = Math.max(0, n - 10 - n % 2); i < n; i++) t += (i % 2 ? " " : (i ? "  " : "") + (i / 2 + 1) + ". ") + g.san[i]; return t }
    function side(c) { return c === "w" ? "White" : "Black" }
    function result() {
        if (!g) return ""
        if (g.status === "aborted" || g.status === "noStart") return "Game cancelled"
        if (g.status === "unavailable") return "This game cannot be shown"
        return g.winner === "" ? "Draw" : !mine || two ? side(g.winner) + " won" : g.winner === g.me ? "You won" : "You lost"
    }
    function why() {
        var s = g ? g.status : ""
        return s === "mate" ? "Checkmate" : s === "resign" ? side(g.winner === "w" ? "b" : "w") + " resigned" : s === "outoftime" ? "Time is up" : s === "timeout" ? "The other player left" : s === "stalemate" ? "Stalemate" : s === "repetition" ? "The same position three times" : s === "fifty" ? "50 moves without progress" : s === "agreed" ? "Both agreed" : s === "noStart" ? "No first move in time" : s === "cheat" ? "Ended by Lichess" : ""
    }
    function says() {
        if (!g) return ""
        if (g.net === "lost") return "Connection lost, trying again..."
        if (!g.loaded) return puz ? "Getting a puzzle..." : "Connecting..."
        if (g.foreign) return g.variant + " cannot be shown here"
        if (puz) return g.puzzle.state === "solved" ? (g.puzzle.helped ? "Solved" : "Solved at once!") : g.puzzle.state === "shown" ? "This is the solution" : g.puzzle.state === "wrong" ? "Not that one. Try again" : g.turn === g.me ? "Best move for " + side(g.me) + "?" : "Right!"
        if (tv) return "Lichess TV"
        if (g.over) return result()
        if (g.pending) return "Sending your move..."
        if (g.gone > 0) return "The other player has left"
        if (two) return side(g.turn) + " to move"
        return g.turn === g.me ? "Your move" : g.local ? "Thinking..." : g.back === "me" ? "Takeback asked for" : g.draw === "me" ? "Draw offered" : "Their move"
    }
    // what stands in the row of buttons: an offer to answer, or the usual
    property string offer: !play || !g || g.over ? "" : asked !== "" ? "ask" : g.draw === "they" ? "draw" : g.back === "they" ? "back" : g.gone === 0 ? "gone" : ""
    function offerText() { return offer === "ask" ? "Play " + asked.substring(0, 2) + " - " + asked.substring(2, 4) + "?" : offer === "draw" ? "Draw offered" : offer === "back" ? "Take back a move?" : "The other player left" }
    function answer(y) {
        if (offer === "ask") { var u = asked; asked = ""; if (y) app.send("move?uci=" + u) }
        else if (offer === "draw") app.send("act?what=" + (y ? "draw" : "nodraw"))
        else if (offer === "back") app.send("act?what=" + (y ? "back" : "noback"))
        else if (y) app.send("act?what=claim")
    }

    Timer { id: soon; interval: 420; onTriggered: if (gm.goal !== gm.shown) { if (bd.held >= 0 || bd.promo !== "") restart(); else turning.start() } }
    SequentialAnimation {
        id: turning
        NumberAnimation { target: bd; property: "opacity"; to: 0.15; duration: 110 }
        ScriptAction { script: gm.shown = gm.goal }
        NumberAnimation { target: bd; property: "opacity"; to: 1; duration: 130 }
    }
    Board {
        id: bd
        enabled: !turning.running                  // no tap may land on a square that is just moving away
        x: gm.half ? 6 : 46; y: gm.half ? 6 : 62; sq: gm.half ? 48 : 82
        board: gm.old ? gm.old.board : gm.g && gm.g.loaded ? gm.g.board : ""
        flip: gm.flip; last: gm.old ? gm.old.last : gm.g ? gm.g.last : ""; check: gm.old ? gm.old.check : gm.g ? gm.g.check : ""
        hint: gm.puz && gm.g.puzzle ? gm.g.puzzle.hint : ""; wanted: gm.asked
        legal: gm.old || !gm.g ? [] : gm.g.legal; ply: gm.seen
        onMoved: gm.want(uci)
    }
    // full screen: a player above and one below; half screen: both beside the board
    Bar { objectName: "bar:above"; visible: !gm.puz; small: gm.half; x: gm.half ? 402 : 46; y: gm.half ? 6 : 2; width: gm.half ? 338 : 656; g: gm.g; board: bd.board; black: !gm.flip }
    Bar { objectName: "bar:below"; visible: !gm.puz; small: gm.half; x: gm.half ? 402 : 46; y: gm.half ? 332 : 720; width: gm.half ? 338 : 656; g: gm.g; board: bd.board; black: gm.flip }
    T { visible: gm.puz; x: gm.half ? 402 : 46; y: gm.half ? 12 : 12; kind: "title"; font.pixelSize: gm.half ? 26 : 32; width: gm.half ? 338 : 656; text: gm.g && gm.g.puzzle && gm.g.loaded ? "Puzzle " + gm.g.puzzle.rating : "Puzzle" }
    T { visible: gm.puz || gm.half; x: gm.half ? 402 : 46; y: !gm.half ? 732 : gm.puz ? 52 : 70; kind: "head"; font.pixelSize: gm.half ? 23 : 28; width: gm.half ? 338 : 656; color: gm.puz && gm.g.puzzle ? (gm.g.puzzle.state === "wrong" ? "#ff9a90" : gm.g.puzzle.state === "solved" ? "#a5d860" : "#f0eeea") : "#f0eeea"; text: gm.says() }
    T { visible: gm.half && !gm.puz && !gm.tv; x: 402; y: 102; width: 338; kind: "small"; wrapMode: Text.Wrap; maximumLineCount: 2; text: gm.moves() }

    // ---- the buttons
    Item {
        x: gm.half ? 402 : 10; y: gm.half ? (gm.puz ? 100 : 162) : 784; width: gm.half ? 338 : 728; height: gm.half ? 164 : 68
        Row {                                      // an offer
            visible: gm.offer !== "" && !gm.half; spacing: 10
            T { kind: "head"; width: 388; height: 68; verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter; text: gm.offerText() }
            Btn { objectName: "yes"; width: 160; kind: "fill"; label: gm.offer === "gone" ? "Claim win" : "Yes"; onClicked: gm.answer(true) }
            Btn { objectName: "no"; visible: gm.offer !== "gone"; width: 160; label: "No"; onClicked: gm.answer(false) }
        }
        Column {
            visible: gm.offer !== "" && gm.half; spacing: 8
            T { kind: "head"; width: 338; height: 60; verticalAlignment: Text.AlignVCenter; text: gm.offerText() }
            Row { spacing: 8
                Btn { objectName: "yes"; width: 165; kind: "fill"; label: gm.offer === "gone" ? "Claim win" : "Yes"; onClicked: gm.answer(true) }
                Btn { objectName: "no"; visible: gm.offer !== "gone"; width: 165; label: "No"; onClicked: gm.answer(false) }
            }
        }
        Flow {                                     // the usual
            visible: gm.offer === ""; width: parent.width; spacing: 8
            property int w: gm.half ? 78 : 80
            Btn { objectName: "leave"; width: parent.w; kind: "icon"; icon: "arrow_back"; onClicked: app.send("home") }
            Btn { objectName: "older"; visible: gm.play; width: parent.w; kind: "icon"; icon: "chevron_left"; on: gm.seen > 0 && gm.g !== null && gm.g.loaded; onClicked: gm.look(gm.seen - 1) }
            Btn { objectName: "newer"; visible: gm.play; width: parent.w; kind: "icon"; icon: "chevron_right"; on: gm.old !== null; onClicked: gm.look(gm.seen + 1) }
            Btn { objectName: "hint"; visible: gm.puz; width: gm.half ? 120 : 140; label: "Hint"; on: gm.g !== null && gm.g.loaded && !gm.g.over; onClicked: app.send("puzzle/help") }
            Btn { objectName: "solution"; visible: gm.puz; width: gm.half ? 120 : 170; size_: gm.half ? 22 : 24; label: "Solution"; on: gm.g !== null && gm.g.loaded && !gm.g.over; onClicked: app.send("puzzle/help?all=1") }
            Btn { objectName: "next"; visible: gm.puz; width: gm.half ? 252 : 170; kind: gm.g !== null && gm.g.over ? "fill" : "soft"; label: "Next puzzle"; onClicked: app.send("puzzle") }
            Btn { objectName: "full"; visible: gm.half; width: parent.w; kind: "icon"; icon: "fullscreen"; onClicked: app.fullScreenAsked() }
            T { visible: !gm.puz && !gm.half; width: gm.two ? 216 : gm.play ? 304 : 464; height: 68; verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter; kind: "head"; text: gm.old ? gm.moveText(gm.seen) : gm.says() }
            Btn { objectName: "turn"; visible: !gm.half && !gm.play && !gm.puz; width: 160; label: "Turn board"; size_: 21; onClicked: gm.turned = !gm.turned }
            Btn { objectName: "rotate"; visible: gm.two; width: parent.w; kind: "icon"; icon: "autorenew"; lit: gm.auto_; onClicked: { var y = !gm.auto_; if (y) gm.turned = false; app.send("set?key=rotate&value=" + (y ? 1 : 0)); app.say(y ? "The board turns after each move" : "The board stays as it is") } }
            Btn { objectName: "menu"; visible: gm.play; width: gm.half ? (gm.two ? 252 : 338) : 152; label: "Menu"; onClicked: gm.menu = true }
        }
    }

    // ---- the menu of a game, and its result
    Rectangle {
        visible: gm.menu || (gm.play && gm.g.over && !gm.closed); anchors.fill: parent; color: "#90000000"
        MouseArea { anchors.fill: parent; onClicked: { gm.menu = false; if (gm.g && gm.g.over) gm.closed = true } }
        Rectangle {
            anchors.centerIn: parent; width: gm.half ? 700 : 560; height: inner.height + 40; radius: 20; color: "#302e2b"; border.width: 2; border.color: "#5a564f"
            MouseArea { anchors.fill: parent }
            Column {
                id: inner
                property bool over: gm.g !== null && gm.g.over
                property int w: gm.half ? 325 : 520
                x: 20; y: 20; width: parent.width - 40; spacing: 10
                T { kind: "title"; width: parent.width; horizontalAlignment: Text.AlignHCenter; text: inner.over ? gm.result() : "Game" }
                T { visible: inner.over && text !== ""; width: parent.width; horizontalAlignment: Text.AlignHCenter; color: "#b5b1ab"; text: gm.why() + (gm.g && gm.g.diff !== null ? (gm.why() !== "" ? ",  " : "") + "rating " + (gm.g.diff > 0 ? "+" : "") + gm.g.diff : "") }
                Flow {
                    width: parent.width; spacing: 10
                    Btn { objectName: "again"; visible: inner.over && gm.mine; width: inner.w; kind: "fill"; label: gm.g && (gm.two || gm.g.white.ai + gm.g.black.ai > 0) ? "Play again" : "New opponent"; onClicked: { gm.closed = true; app.send("act?what=again") } }
                    Btn { objectName: "rematch"; visible: inner.over && gm.mine && !gm.two && gm.g.white.ai + gm.g.black.ai === 0; width: inner.w; label: "Ask for a rematch"; onClicked: { gm.closed = true; app.send("act?what=rematch") } }
                    Btn { objectName: "show"; visible: inner.over; width: inner.w; label: "Look at the game"; onClicked: { gm.closed = true; gm.menu = false } }
                    Btn { objectName: "home"; visible: inner.over; width: inner.w; label: "To the start"; onClicked: app.send("home") }
                    Btn { objectName: "askdraw"; visible: !inner.over && gm.g !== null && !gm.g.abort && !gm.g.local; width: inner.w; label: !gm.two ? "Offer a draw" : gm.sureDraw ? "Tap again: both agree" : "Agree on a draw"; onClicked: { if (gm.two && !gm.sureDraw) gm.sureDraw = true; else { gm.menu = false; app.send("act?what=draw") } } }
                    Btn { objectName: "askback"; visible: !inner.over && gm.g !== null && !gm.g.abort; width: inner.w; label: gm.g && (gm.g.local || gm.two) ? "Take back a move" : "Ask to take back a move"; onClicked: { gm.menu = false; app.send("act?what=back") } }
                    Btn { objectName: "abort"; visible: !inner.over && gm.g !== null && gm.g.abort; width: inner.w; kind: "bad"; label: "Cancel the game"; onClicked: { gm.menu = false; app.send("act?what=abort") } }
                    Btn { objectName: "resign"; visible: !inner.over && gm.g !== null && !gm.g.abort; width: inner.w; kind: "bad"; label: gm.sure ? "Tap again to resign" : gm.two ? gm.side(gm.g.turn) + " resigns" : "Resign"; onClicked: { if (gm.sure) { gm.menu = false; app.send("act?what=resign") } else gm.sure = true } }
                    Btn { objectName: "flip"; visible: !inner.over && !gm.auto_; width: inner.w; label: "Turn the board"; onClicked: { gm.turned = !gm.turned; gm.menu = false } }
                }
            }
        }
    }
}
