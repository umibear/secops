import QtQuick
import QtQuick.Controls

// A word on a filled tag: a severity, RANSOMWARE.
Rectangle {
    id: badge
    property string text
    property color fill: theme.colors.muted

    implicitWidth: word.implicitWidth + 10
    implicitHeight: word.implicitHeight + 2
    color: fill
    radius: Math.min(2, theme.radius)

    Label {
        id: word
        anchors.centerIn: parent
        text: badge.text
        textFormat: Text.PlainText
        font.pixelSize: Math.round(10 * theme.textScale)
        font.bold: true
        color: theme.background
    }
}
