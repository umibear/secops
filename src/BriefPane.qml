import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One section of the briefing, titled like a console pane: [ HEADLINES ] ──── 31 items.
Item {
    id: pane
    property string label
    property string note
    // The pane the keyboard is in.
    property bool current: false
    default property alias content: body.data
    signal picked()

    Rectangle {
        anchors.fill: parent
        color: "transparent"
        radius: theme.radius
        border.width: 1
        border.color: pane.current ? Qt.alpha(theme.accent, 0.7) : Qt.alpha(theme.colors.muted, 0.3)
    }

    // A click anywhere in the pane brings the keyboard to it.
    TapHandler { onTapped: pane.picked() }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                text: "[ " + pane.label + " ]"
                font.bold: true
                color: theme.accent
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Qt.alpha(theme.colors.muted, 0.35)
            }
            Label {
                visible: text !== ""
                Layout.maximumWidth: pane.width / 2
                elide: Text.ElideRight
                text: pane.note
                font.pixelSize: Math.round(11 * theme.textScale)
                color: theme.colors.muted
            }
        }

        Item {
            id: body
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
    }
}
