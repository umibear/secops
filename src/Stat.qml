import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One number with its name over it.
Rectangle {
    id: stat
    property string label
    property string value
    property color tint: theme.foreground

    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + 16
    radius: Math.min(4, theme.radius)
    color: Qt.alpha(tint, 0.06)
    border.width: 1
    border.color: Qt.alpha(tint, 0.35)

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 8
        spacing: 0

        Label {
            Layout.fillWidth: true
            text: stat.label
            font.pixelSize: Math.round(10 * theme.textScale)
            color: theme.colors.muted
            elide: Text.ElideRight
        }
        Label {
            Layout.fillWidth: true
            text: stat.value
            textFormat: Text.PlainText
            font.pixelSize: Math.round(17 * theme.textScale)
            font.bold: true
            color: stat.tint
            elide: Text.ElideRight
        }
    }
}
