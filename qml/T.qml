// a piece of text in one of the sizes of the app
import QtQuick 2.0

Text {
    property string kind: "body"                  // title, head, body, small
    color: kind === "small" ? "#b5b1ab" : "#f0eeea"
    font.pixelSize: kind === "title" ? 32 : kind === "head" ? 26 : kind === "small" ? 20 : 24
    font.bold: kind === "title" || kind === "head"
    elide: Text.ElideRight
    textFormat: Text.PlainText                    // names of people are never markup
}
