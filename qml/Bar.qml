// one player: name, rating, what has been taken, the clock
import QtQuick 2.0

Item {
    id: bar
    property bool black: false
    property var g: null
    property string board: ""
    property bool small: false
    property var who: g ? (black ? g.black : g.white) : null
    property string under: !who ? "" : who.ai ? "Level " + who.ai : who.rating > 0 ? "" + who.rating : ""      // in the half screen, below the name
    property bool running: g !== null && g.run === (black ? "b" : "w")
    property real rest: g ? Math.max(0, (black ? g.b : g.w) - (running ? g.age + app.tick - app.gotAt : 0)) : 0
    function time(ms) {
        var s = Math.floor(ms / 1000), h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60
        s = s % 60
        if (ms < 20000 && h === 0 && m === 0) return "0:" + (s < 10 ? "0" : "") + s + "." + Math.floor(ms / 100) % 10
        return (h ? h + ":" + (m < 10 ? "0" : "") : "") + m + ":" + (s < 10 ? "0" : "") + s
    }
    // the pieces this side has more of than the other, and by how much it is ahead
    function ahead() {
        var n = { p: 0, n: 0, b: 0, r: 0, q: 0 }, v = { p: 1, n: 3, b: 3, r: 5, q: 9 }, out = [], sum = 0, i, c, k
        for (i = 0; i < board.length; i++) { c = board.charAt(i); k = c.toLowerCase(); if (n[k] !== undefined) n[k] += (c === k) === black ? 1 : -1 }
        for (k in v) { sum += n[k] * v[k]; for (i = 0; i < n[k]; i++) out.push((black ? "w" : "b") + k.toUpperCase()) }
        return { list: out, sum: sum }
    }
    property var more: ahead()
    height: 58
    Rectangle { x: 0; width: 14; height: 14; radius: 7; anchors.verticalCenter: parent.verticalCenter; color: bar.black ? "#101010" : "#ffffff"; border.width: 2; border.color: "#8a857d" }
    T {
        id: nm
        x: 24; y: bar.small ? (bar.under !== "" || bar.more.list.length ? 4 : 15) : bar.more.list.length ? 2 : 14; kind: "head"; font.pixelSize: bar.small ? 22 : 25; width: Math.min(implicitWidth, clock.x - x - 10)
        text: bar.who ? (bar.who.title !== "" ? bar.who.title + " " : "") + bar.who.name + (bar.who.ai && !bar.small ? ", level " + bar.who.ai : bar.who.rating && !bar.small ? "  " + bar.who.rating + (bar.who.unsure ? "?" : "") : "") : ""
    }
    Row {
        x: 24; y: 32; height: 24; spacing: -9
        T { visible: bar.small && bar.under !== ""; kind: "small"; text: bar.under + "     " }
        Repeater { model: bar.more.list.length > 9 ? bar.more.list.slice(0, 9) : bar.more.list; Image { source: "pieces/" + modelData + "-24.png" } }
        T { visible: bar.more.sum > 0; kind: "small"; text: "     +" + bar.more.sum }
    }
    Rectangle {
        id: clock
        property bool short_: bar.g !== null && bar.g.kind === "play" && bar.rest < 30000 && !bar.g.over
        visible: bar.g !== null && bar.g.clock
        anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; width: visible ? (bar.small ? 122 : 150) : 0; height: 52; radius: 10
        color: short_ ? (bar.running ? "#c03a30" : "#5a2a26") : bar.running ? "#629924" : "#3a3734"
        Text { anchors.centerIn: parent; text: bar.time(bar.rest); color: "#ffffff"; font.pixelSize: bar.small ? 30 : 36; font.bold: true }
    }
}
