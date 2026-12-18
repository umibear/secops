import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Where the headlines come from: the sites the app comes with, each to turn
// off, and feeds of the user's own to add.
Dialog {
    id: dialog

    // Mirrored by hand: a dialog does not inherit the window's mirroring.
    property bool rightToLeft: false
    // What was wrong with the address last tried.
    property string problem
    // The height of the window it opens in.
    property real room: 600

    function add() {
        if (feedField.text.trim() === "")
            return
        problem = backend.addFeed(feedField.text)
        if (problem === "")
            feedField.text = ""
    }

    anchors.centerIn: Overlay.overlay
    modal: true
    title: qsTr("Sources")
    Material.roundedScale: theme.radius
    Overlay.modal: Rectangle { color: Qt.alpha(theme.background, 0.75) }
    background: Rectangle {
        color: theme.background
        border.color: theme.colors.selection
        radius: theme.radius
    }
    standardButtons: Dialog.Close
    onOpened: { problem = ""; feedField.text = ""; feedField.forceActiveFocus() }

    // With many feeds, or in a low window, the list scrolls.
    Flickable {
        id: scroll
        implicitWidth: 520
        implicitHeight: Math.min(column.implicitHeight, dialog.room - 170)
        contentHeight: column.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: scroll.contentHeight > scroll.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }

        ColumnLayout {
            id: column
            width: scroll.width - (scroll.contentHeight > scroll.height ? 14 : 0)
            spacing: 12
            LayoutMirroring.enabled: dialog.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                text: qsTr("Headlines from")
                color: theme.colors.muted
                font.pixelSize: Math.round(11 * theme.textScale)
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4

                Repeater {
                    model: backend.sites
                    delegate: CheckBox {
                        required property var modelData
                        objectName: "source-" + modelData.id
                        text: modelData.name
                        checked: backend.sitesOff.indexOf(modelData.id) < 0
                        onClicked: backend.toggleSource(modelData.id)
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Your own feeds: every headline of theirs shows, whatever the topics")
                color: theme.colors.muted
                font.pixelSize: Math.round(11 * theme.textScale)
                wrapMode: Text.Wrap
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                Repeater {
                    model: backend.feeds
                    delegate: RowLayout {
                        id: feed
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 8

                        PlainLabel {
                            text: feed.modelData.code
                            font.bold: true
                            font.pixelSize: Math.round(11 * theme.textScale)
                            color: theme.accent
                        }
                        PlainLabel {
                            Layout.fillWidth: true
                            text: feed.modelData.url
                            elide: Text.ElideMiddle
                            font.pixelSize: Math.round(11 * theme.textScale)
                        }
                        Chip {
                            objectName: "remove-" + feed.modelData.code
                            label: qsTr("remove")
                            flag: false
                            tint: theme.colors.red
                            onClicked: backend.removeFeed(feed.modelData.url)
                        }
                    }
                }
            }
            TextField {
                id: feedField
                objectName: "feed"
                Layout.fillWidth: true
                placeholderText: qsTr("Add the address of an RSS or Atom feed")
                Material.roundedScale: theme.radius
                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase
                onTextEdited: dialog.problem = ""
                onAccepted: dialog.add()
            }
            PlainLabel {
                objectName: "feedProblem"
                Layout.fillWidth: true
                visible: text !== ""
                text: dialog.problem
                wrapMode: Text.Wrap
                elide: Text.ElideNone
                font.pixelSize: Math.round(11 * theme.textScale)
                color: theme.colors.red
            }
            }
    }
}
