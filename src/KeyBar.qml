import QtQuick
import QtQuick.Controls

// The keys that matter most, along the bottom as a console program shows
// them. Each is pressed or clicked, so nobody has to find the shortcuts
// before they can fetch, filter or mark things read.
Flow {
    id: bar
    // One entry a key: { name, keys, label, on, run }.
    property var entries: []
    spacing: 18

    Repeater {
        model: bar.entries
        delegate: Item {
            id: entry
            required property var modelData
            objectName: "key-" + modelData.name
            implicitWidth: words.implicitWidth
            implicitHeight: words.implicitHeight + 6

            Row {
                id: words
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6

                Label {
                    text: entry.modelData.keys
                    font.pixelSize: Math.round(11 * theme.textScale)
                    font.bold: true
                    color: theme.accent
                }
                Label {
                    text: entry.modelData.label
                    font.pixelSize: Math.round(11 * theme.textScale)
                    font.bold: entry.modelData.on === true
                    color: entry.modelData.on === true ? theme.accent
                         : hover.hovered ? theme.foreground : theme.colors.muted
                }
            }
            HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: entry.modelData.run() }
        }
    }
}
