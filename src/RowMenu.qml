import QtQuick
import QtQuick.Controls

// What a right click on a row offers: everything the keys do to a row.
Menu {
    id: rowMenu

    // The row it is about: where it is, what it is, and the CVE it names.
    property string pane
    property int index: -1
    property var row: ({})
    property string cve

    // "link" or "cve": the window copies it, and says that it did.
    signal copyAsked(string what)

    padding: 4
    // As wide as its longest line, which names a CVE.
    width: Math.max(openLine.implicitWidth, detailLine.shown ? detailLine.implicitWidth : 0,
                    linkLine.implicitWidth, readLine.implicitWidth) + leftPadding + rightPadding
    // Material's own leaves a custom window color see-through.
    background: Rectangle {
        color: theme.background
        border.color: theme.colors.selection
        radius: theme.radius
    }

    MenuRow {
        id: openLine
        objectName: "menuOpen"
        text: qsTr("Open in the browser")
        onTriggered: backend.openInBrowser(rowMenu.pane, rowMenu.index)
    }
    MenuRow {
        id: detailLine
        objectName: "menuDetail"
        text: qsTr("Show everything about %1").arg(rowMenu.cve)
        shown: rowMenu.cve !== ""
        onTriggered: backend.showDetail(rowMenu.pane, rowMenu.index)
    }
    MenuRow {
        id: linkLine
        objectName: "menuLink"
        text: qsTr("Copy the link")
        onTriggered: rowMenu.copyAsked("link")
    }
    MenuRow {
        objectName: "menuCve"
        text: qsTr("Copy %1").arg(rowMenu.cve)
        shown: rowMenu.cve !== ""
        onTriggered: rowMenu.copyAsked("cve")
    }
    MenuRow {
        id: readLine
        objectName: "menuRead"
        text: rowMenu.row.read ? qsTr("Mark unread") : qsTr("Mark read")
        // A CTF is not something one has read or not.
        shown: (rowMenu.row.ids || []).length > 0
        onTriggered: backend.toggleRead(rowMenu.pane, rowMenu.index)
    }
}
