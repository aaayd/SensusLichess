// the keyboard on the screen: the unit offers apps none. Letters, digits, _ and -: all that names and codes consist of
import QtQuick 2.0

Column {
    id: keys
    property int high: 64
    property bool big: false
    signal press(string key)
    spacing: 8
    Repeater {
        model: [["1","2","3","4","5","6","7","8","9","0"], ["q","w","e","r","t","y","u","i","o","p"], ["a","s","d","f","g","h","j","k","l","_"], ["UP","z","x","c","v","b","n","m","-","DEL"]]
        Row {
            id: line
            property var row_: modelData
            spacing: 8
            Repeater {
                model: line.row_
                Rectangle {
                    objectName: "key:" + modelData
                    width: (keys.width - 72) / 10; height: keys.high; radius: 10
                    color: hit.pressed ? "#8a857d" : modelData === "UP" && keys.big ? "#3692e7" : modelData.length > 1 ? "#5a564f" : "#45423e"
                    Ic { visible: modelData === "DEL"; anchors.centerIn: parent; size: 32; name: "backspace" }
                    Text { visible: modelData !== "DEL"; anchors.centerIn: parent; color: "#ffffff"; font.pixelSize: modelData === "UP" ? 20 : 30; text: modelData === "UP" ? "ABC" : keys.big ? modelData.toUpperCase() : modelData }
                    MouseArea { id: hit; anchors.fill: parent; onClicked: { if (modelData === "UP") keys.big = !keys.big; else keys.press(modelData === "DEL" ? "DEL" : keys.big ? modelData.toUpperCase() : modelData) } }
                }
            }
        }
    }
}
