import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One section of the briefing, titled like a console pane: [ HEADLINES ] ──── 31 items.
// A pane that shares its place with others names them in its title, as a
// terminal multiplexer names its windows: KEV 5  [ THREAT INTEL ]  CTF.
Item {
    id: pane
    property string label
    property string note
    // The pane the keyboard is in.
    property bool current: false
    readonly property int titleSize: Math.round(13 * theme.textScale)
    default property alias content: body.data
    // The panes that share this one's place, as { name, label }, which of
    // them this is, and how much is unread in each by name. None when it has
    // the place to itself.
    property var tabs: []
    property string tab
    property var unread: ({})
    signal picked()
    signal tabPicked(string name)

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
            id: title
            Layout.fillWidth: true
            spacing: 8

            Row {
                id: titles
                spacing: 8

                Label {
                    visible: pane.tabs.length === 0
                    text: "[ " + pane.label + " ]"
                    font.bold: true
                    color: theme.accent
                }
                Repeater {
                    model: pane.tabs
                    delegate: Label {
                        id: name
                        required property var modelData
                        readonly property bool on: modelData.name === pane.tab
                        objectName: pane.objectName + "-tab-" + modelData.name
                        text: on ? "[ " + pane.label + " ]"
                                 : modelData.label + (pane.unread[modelData.name] > 0 ? " " + pane.unread[modelData.name] : "")
                        font.bold: on
                        font.pixelSize: on ? pane.titleSize : Math.round(11 * theme.textScale)
                        color: on ? theme.accent : hover.hovered ? theme.foreground : theme.colors.muted
                        HoverHandler { id: hover; enabled: !name.on; cursorShape: Qt.PointingHandCursor }
                        TapHandler { enabled: !name.on; onTapped: pane.tabPicked(name.modelData.name) }
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Qt.alpha(theme.colors.muted, 0.35)
            }
            Label {
                // The note gives way to the names: it shortens, then goes.
                readonly property real room: title.width - titles.width - 3 * title.spacing
                visible: text !== "" && room > 24
                Layout.maximumWidth: Math.max(0, Math.min(pane.width / 2, room))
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
