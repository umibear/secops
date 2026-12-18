import QtQuick
import QtQuick.Controls

// One line of a row's menu, drawn in the theme's own colors and as tall as a
// line of the lists, where Material's would be a touch target.
MenuItem {
    id: line
    // A line that does not apply is taken out, not greyed.
    property bool shown: true

    visible: shown
    height: shown ? implicitHeight : 0
    topPadding: 7
    bottomPadding: 7
    leftPadding: 14
    rightPadding: 14
    font.pixelSize: Math.round(12 * theme.textScale)

    contentItem: Label {
        text: line.text
        textFormat: Text.PlainText
        font: line.font
        color: !line.enabled ? theme.colors.muted : line.highlighted ? theme.accent : theme.foreground
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: Math.min(4, theme.radius)
        color: line.highlighted ? theme.colors.selection : "transparent"
    }
}
