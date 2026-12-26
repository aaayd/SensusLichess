// a button: "fill" the main one, "soft" the others, "bad" one that ends something, "icon" only a picture
import QtQuick 2.0

Rectangle {
    id: b
    property string label: ""
    property string icon: ""
    property string kind: "soft"
    property bool on: true
    property int size_: 24
    property bool lit: false                      // a switch that is on
    signal clicked()
    width: kind === "icon" ? 68 : Math.max(110, row.width + 40); height: 68; radius: 12
    opacity: on ? 1 : 0.4
    color: kind === "fill" || lit ? (touch.pressed ? "#4d7a1b" : "#629924") : kind === "bad" ? (touch.pressed ? "#80302a" : "#a8423a") : touch.pressed ? "#5c5852" : "#45423e"
    Row {
        id: row
        anchors.centerIn: parent; spacing: 10
        Ic { name: b.icon; size: 34; visible: b.icon !== ""; anchors.verticalCenter: parent.verticalCenter }
        Text { visible: b.label !== ""; text: b.label; textFormat: Text.PlainText; color: "#ffffff"; font.pixelSize: b.size_; font.bold: true; anchors.verticalCenter: parent.verticalCenter }
    }
    MouseArea { id: touch; anchors.fill: parent; enabled: b.on; onClicked: b.clicked() }
}
