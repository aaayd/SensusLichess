// the top of a page: back, and its name
import QtQuick 2.0

Item {
    id: head
    property string title: ""
    signal back()
    width: parent ? parent.width : 0; height: app.tile ? 72 : 90
    Btn { objectName: "back"; x: 10; anchors.verticalCenter: parent.verticalCenter; kind: "icon"; icon: "arrow_back"; onClicked: head.back() }
    T { x: 96; kind: "title"; width: parent.width - 116; anchors.verticalCenter: parent.verticalCenter; text: head.title }
}
