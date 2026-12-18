import QtQuick
import QtQuick.Controls

// A pane's list. The row the keyboard is on is highlighted only while the
// pane has the keyboard and the window shows its cursor, and an empty list
// says why it is empty.
ListView {
    id: list
    // The backend's name for this list: news, vulns, kev or ctf.
    property string pane
    property bool current: false
    // Whether the row the keyboard is on is marked at all: not before a row
    // was chosen, nor after a rest.
    property bool cursor: true
    property string emptyText
    // Until the user moves down the list, the highlight stays on the newest
    // row: a fetch that adds rows above it would otherwise carry it down.
    property bool pinned: true
    signal picked()
    // A row was clicked, which shows the cursor on it.
    signal chosen()
    // A row was right-clicked: the window shows what can be done with it.
    signal menuAsked(int index, point at)

    function moved() { pinned = currentIndex <= 0 }

    Connections {
        target: list.model
        function onRowsInserted() {
            if (list.pinned)
                Qt.callLater(function() { list.currentIndex = 0; list.positionViewAtBeginning() })
        }
        function onModelReset() {
            list.pinned = true
            Qt.callLater(function() { list.currentIndex = 0; list.positionViewAtBeginning() })
        }
    }

    clip: true
    boundsBehavior: Flickable.StopAtBounds
    highlightMoveDuration: 0
    spacing: 2
    ScrollBar.vertical: ScrollBar { }

    Label {
        anchors.centerIn: parent
        width: parent.width - 32
        visible: list.count === 0
        text: "> " + list.emptyText
        textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        color: theme.colors.muted
    }
}
