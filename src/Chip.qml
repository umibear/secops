import QtQuick
import QtQuick.Controls

// A filter that is on or off, written like a console flag: [x] linux.
Rectangle {
    id: chip
    property string label
    property bool on: false
    property color tint: theme.accent
    // A chip that does something other than toggle shows its label alone.
    property bool flag: true
    signal clicked()

    implicitWidth: word.implicitWidth + 16
    implicitHeight: word.implicitHeight + 8
    radius: Math.min(4, theme.radius)
    color: on ? Qt.alpha(tint, 0.10) : "transparent"
    border.width: 1
    border.color: on ? Qt.alpha(tint, 0.6) : Qt.alpha(theme.colors.muted, hover.hovered ? 0.8 : 0.4)

    Label {
        id: word
        anchors.centerIn: parent
        text: !chip.flag ? chip.label : (chip.on ? "[x] " : "[ ] ") + chip.label
        textFormat: Text.PlainText
        font.pixelSize: Math.round(11 * theme.textScale)
        font.bold: chip.on
        color: chip.on ? chip.tint : theme.colors.muted
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: chip.clicked() }
}
