import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// What is shown: the topics and the watchlist for the headlines, the
// ecosystems and vendors for the advisories, and whether to notify. The same
// switches the chips in the panes are, and the one place a word is added.
Dialog {
    id: dialog

    // Mirrored by hand: a dialog does not inherit the window's mirroring.
    property bool rightToLeft: false
    // The height of the window it opens in.
    property real room: 600

    anchors.centerIn: Overlay.overlay
    modal: true
    title: qsTr("Filters")
    Material.roundedScale: theme.radius
    // Material dims a dark window with white; dim with the theme's own.
    Overlay.modal: Rectangle { color: Qt.alpha(theme.background, 0.75) }
    // Material's own dialog background leaves the content area see-through
    // with a custom window color; draw one.
    background: Rectangle {
        color: theme.background
        border.color: theme.colors.selection
        radius: theme.radius
    }
    standardButtons: Dialog.Close
    onOpened: { wordField.text = ""; wordField.forceActiveFocus() }

    // In a low window the filters scroll rather than run off its edge.
    Flickable {
        id: filterScroll
        implicitWidth: 520
        implicitHeight: Math.min(filterColumn.implicitHeight, dialog.room - 170)
        contentHeight: filterColumn.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: filterScroll.contentHeight > filterScroll.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }

        ColumnLayout {
            id: filterColumn
            width: filterScroll.width - (filterScroll.contentHeight > filterScroll.height ? 14 : 0)
            spacing: 12
            LayoutMirroring.enabled: dialog.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label { text: qsTr("Headlines on these topics"); color: theme.colors.muted; font.pixelSize: Math.round(11 * theme.textScale) }
            Flow {
                Layout.fillWidth: true
                spacing: 4

                Repeater {
                    model: backend.topicNames
                    delegate: CheckBox {
                        required property string modelData
                        text: modelData
                        checked: backend.topics.indexOf(modelData) >= 0
                        onClicked: backend.toggleTopic(modelData)
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Your watchlist: its headlines always show, and every pane marks what names it")
                color: theme.colors.muted
                font.pixelSize: Math.round(11 * theme.textScale)
                wrapMode: Text.Wrap
            }
            Flow {
                Layout.fillWidth: true
                visible: backend.words.length > 0
                spacing: 6

                Repeater {
                    model: backend.words
                    delegate: Chip {
                        required property string modelData
                        label: modelData + " ×"
                        on: true
                        flag: false
                        tint: theme.colors.cyan
                        onClicked: backend.removeWord(modelData)
                    }
                }
            }
            TextField {
                id: wordField
                objectName: "word"
                Layout.fillWidth: true
                placeholderText: qsTr("Add a vendor, product or word, such as fortinet")
                Material.roundedScale: theme.radius
                onAccepted: if (text.trim() !== "" && backend.addWord(text)) text = ""
            }

            Label { text: qsTr("Advisories for these ecosystems"); color: theme.colors.muted; font.pixelSize: Math.round(11 * theme.textScale) }
            Flow {
                Layout.fillWidth: true
                spacing: 4

                Repeater {
                    model: backend.ecosystemList.filter(entry => !entry.vendor)
                    delegate: CheckBox {
                        required property var modelData
                        text: modelData.label
                        checked: backend.ecosystems.indexOf(modelData.eco) >= 0
                        onClicked: backend.toggleEcosystem(modelData.eco)
                    }
                }
            }
            Label { text: qsTr("And these vendors' own"); color: theme.colors.muted; font.pixelSize: Math.round(11 * theme.textScale) }
            Flow {
                Layout.fillWidth: true
                spacing: 4

                Repeater {
                    model: backend.ecosystemList.filter(entry => entry.vendor)
                    delegate: CheckBox {
                        required property var modelData
                        text: modelData.label
                        checked: backend.ecosystems.indexOf(modelData.eco) >= 0
                        onClicked: backend.toggleEcosystem(modelData.eco)
                    }
                }
            }
            CheckBox {
                text: qsTr("Medium and low severity too")
                checked: backend.allSeverities
                onClicked: backend.toggleAllSeverities()
            }

            Label { text: qsTr("While the window is not in front"); color: theme.colors.muted; font.pixelSize: Math.round(11 * theme.textScale) }
            CheckBox {
                objectName: "notify"
                text: qsTr("Notify of new exploited CVEs and the watchlist")
                checked: backend.notify
                onClicked: backend.toggleNotify()
            }
        }
    }
}
