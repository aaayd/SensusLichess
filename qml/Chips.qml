// some choices side by side, one of them chosen
import QtQuick 2.0

Row {
    id: c
    property string tag: ""
    property var names: []
    property int chosen: 0
    property int high: 64
    property int columns_: names.length
    spacing: 8
    Repeater {
        model: c.names
        Rectangle {
            property bool on: index === c.chosen
            width: (c.width - 8 * (c.columns_ - 1)) / c.columns_; height: c.high; radius: 12; color: on ? "#3692e7" : tap.pressed ? "#5c5852" : "#45423e"
            Text { anchors.centerIn: parent; text: modelData; color: "#ffffff"; font.pixelSize: 23; font.bold: parent.on }
            MouseArea { id: tap; objectName: c.tag + ":" + modelData; anchors.fill: parent; onClicked: c.chosen = index }
        }
    }
}
