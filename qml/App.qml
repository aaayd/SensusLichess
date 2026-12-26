// the app: asks the service, keeps what the screens show, and says which screen that is
import QtQuick 2.0

Item {
    id: app
    property string base: "http://127.0.0.1:47190/api/"
    property bool tile: false                     // the half screen
    property bool onScreen: true
    signal fullScreenAsked()

    property var st: null
    property var g: st ? st.g : null
    property var games: []
    property var calls: []
    property int rev: 0
    property int silent: 0
    property bool asking: false
    property double tick: 0                       // now, in ms; moves while a clock runs
    property double gotAt: 0                      // when the state came
    property string page: ""                      // login, code, play, ai (the computer on Lichess), local (the one in the car), two (two people here), friend, settings; the board covers them all
    property string toast: ""
    property int noteN: -1
    property bool waiting: false                  // a game against the computer is being made
    property bool rated: false
    property int level: 2                         // of the computer on Lichess
    property int ownLevel: 2                      // of the one in the car
    property int aiTime: 0
    property int twoTime: 0
    property int side: 1
    property int hard: 1

    function request(method, path, done) {
        var xhr = new XMLHttpRequest()
        xhr.onreadystatechange = function () {
            if (xhr.readyState !== 4) return
            var o = null
            try { o = JSON.parse(xhr.responseText) } catch (e) { o = null }
            if (done) done(o)
        }
        xhr.open(method, base + path)
        xhr.send()
    }
    function send(path, done) { request("POST", path, function (r) { if (r && !r.ok) { app.say(r.error); app.waiting = false } app.asking = false; app.poll(); if (done) done(r) }) }
    function poll() {
        if (asking) return
        asking = true
        request("GET", "state?rev=" + rev, function (s) {
            asking = false
            if (!s) { silent++; return }
            silent = 0
            if (s.same) return
            tick = gotAt = new Date().getTime()
            rev = s.rev
            if (JSON.stringify(s.games) !== JSON.stringify(games)) games = s.games
            if (JSON.stringify(s.calls) !== JSON.stringify(calls)) calls = s.calls
            if (s.g || s.noteN !== noteN) waiting = false
            if (s.g && page !== "settings") page = ""
            if ((page === "login" || page === "code") && s.user && !s.loginBusy) { page = ""; say("Welcome, " + s.user.name) }
            st = s
            if (noteN >= 0 && s.noteN !== noteN && s.note !== "") say(s.note)
            noteN = s.noteN
        })
    }
    function say(text) { toast = text; toastTime.restart() }
    function start(what, open_) {
        if (!open_) { page = "login"; return }
        if (what === "tv") send("tv")
        else if (what === "puzzle") send("puzzle?level=" + ["easiest", "normal", "harder"][hard])
        else page = what
    }
    onOnScreenChanged: if (onScreen) poll()

    Timer { interval: app.g ? 200 : 600; repeat: true; triggeredOnStart: true; running: app.onScreen; onTriggered: app.poll() }
    Timer { interval: 100; repeat: true; running: app.onScreen && app.g !== null && app.g.run !== ""; onTriggered: app.tick = new Date().getTime() }
    Timer { id: toastTime; interval: Math.max(2500, app.toast.length * 80); onTriggered: app.toast = "" }

    Rectangle { anchors.fill: parent; color: "#262421" }
    Loader { anchors.fill: parent; source: !app.st ? "" : app.g ? "Game.qml" : app.page === "" ? "Home.qml" : app.page === "settings" ? "Settings.qml" : app.page === "login" ? "Login.qml" : app.page === "code" || app.page === "friend" ? "Type.qml" : "Play.qml" }

    Rectangle {                                   // the search for an opponent, or a challenge that was sent
        visible: app.st !== null && (app.st.seek !== null || app.st.sent !== null) && !app.g; anchors.fill: parent; color: "#d0201e1c"
        MouseArea { anchors.fill: parent }
        Column {
            anchors.centerIn: parent; width: parent.width - 80; spacing: 22
            Item { width: parent.width; height: 90; Image { id: knight; anchors.centerIn: parent; source: "pieces/wN-82.png"
                SequentialAnimation on anchors.verticalCenterOffset { running: knight.visible; loops: Animation.Infinite; NumberAnimation { to: -14; duration: 420; easing.type: Easing.OutQuad } NumberAnimation { to: 0; duration: 420; easing.type: Easing.InQuad } } } }
            T { width: parent.width; kind: "title"; horizontalAlignment: Text.AlignHCenter; text: !app.st ? "" : app.st.seek ? "Looking for an opponent" : app.st.sent ? "Waiting for " + app.st.sent : "" }
            T { width: parent.width; horizontalAlignment: Text.AlignHCenter; color: "#b5b1ab"; text: app.st && app.st.seek ? app.st.seek.minutes + "+" + app.st.seek.inc + (app.st.seek.rated ? ", rated" : ", casual") : "The game begins when the challenge is accepted" }
            Btn { objectName: "stop"; anchors.horizontalCenter: parent.horizontalCenter; width: 240; label: "Cancel"; onClicked: app.send(app.st.seek ? "seek/stop" : "answer?id=sent&yes=0") }
        }
    }
    T {
        visible: !app.st; anchors.centerIn: parent; width: parent.width - 80; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
        text: app.silent < 15 ? "Starting..." : "The app's service does not answer. Close the app and open it again."
    }
    Rectangle {
        visible: app.toast !== "" || (app.st !== null && app.st.error !== "" && !app.g); anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 16
        width: Math.min(parent.width - 40, said.implicitWidth + 56); height: said.height + 30; radius: 14; color: "#f0101010"; border.width: 1; border.color: "#8a857d"
        T { id: said; anchors.centerIn: parent; width: Math.min(implicitWidth, app.width - 96); wrapMode: Text.Wrap; maximumLineCount: 3; horizontalAlignment: Text.AlignHCenter; text: app.toast !== "" ? app.toast : app.st ? app.st.error : "" }
    }                                             // takes no taps: what lies under it can still be pressed
}
