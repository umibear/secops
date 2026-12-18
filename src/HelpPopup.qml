import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Every key the window answers to, and what it does.
Popup {
    id: popup

    // Mirrored by hand: a popup does not inherit the window's mirroring.
    property bool rightToLeft: false

    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    padding: 24
    Overlay.modal: Rectangle { color: Qt.alpha(theme.background, 0.75) }
    background: Rectangle {
        color: theme.background
        border.color: theme.colors.selection
        radius: theme.radius
    }

    ColumnLayout {
        spacing: 8
        LayoutMirroring.enabled: popup.rightToLeft
        LayoutMirroring.childrenInherit: true

        Repeater {
            model: [
                { keys: "↓ ↑  J K", action: qsTr("Move in the list") },
                { keys: "Home End  G ⇧G", action: qsTr("Go to the first or the last") },
                { keys: "Tab  ← →  1–5", action: qsTr("Change pane") },
                { keys: "Return", action: qsTr("Open, unfold a group, or show an exploited CVE") },
                { keys: "O", action: qsTr("Open in the browser") },
                { keys: "D", action: qsTr("Show everything about the row's CVE") },
                { keys: "C  ⇧C", action: qsTr("Copy the link, or the CVE's id") },
                { keys: "Space", action: qsTr("Mark read or unread") },
                { keys: "A", action: qsTr("Mark the whole pane read") },
                { keys: "⇧A", action: qsTr("Mark every pane read") },
                { keys: "U", action: qsTr("Show only what is unread, or everything") },
                { keys: "/", action: qsTr("Search everything") },
                { keys: "F", action: qsTr("Choose topics, your watchlist, ecosystems and vendors") },
                { keys: "S", action: qsTr("Choose the sites, and add feeds of your own") },
                { keys: "R", action: qsTr("Fetch what is new") },
                { keys: "?", action: qsTr("Show or hide the shortcuts") },
                { keys: "Q", action: qsTr("Quit") }
            ]
            delegate: RowLayout {
                required property var modelData
                spacing: 24

                Label {
                    Layout.preferredWidth: Math.round(150 * theme.textScale)
                    text: modelData.keys
                    color: theme.accent
                    font.bold: true
                }
                Label { text: modelData.action }
            }
        }
    }
}
