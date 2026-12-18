import QtQuick
import QtQuick.Layouts

// What every row of a list has: the highlight under the keyboard, the dimming
// once read, and the mouse. A click puts the keyboard on the row, a double
// click opens it, as Return does, and a right click asks what else to do
// with it.
Item {
    id: frame
    required property var row
    required property int index
    // The RowList this row is in, which knows its pane and whether the
    // keyboard is there.
    readonly property var list: ListView.view
    readonly property bool selected: ListView.isCurrentItem && list && list.current && list.cursor
    default property alias content: column.data

    width: list ? list.width : 0
    height: column.implicitHeight + 12

    Rectangle {
        anchors.fill: parent
        radius: Math.min(4, theme.radius)
        color: frame.selected ? theme.colors.selection
             : frame.row.open ? Qt.alpha(theme.accent, 0.08)
             : hover.hovered ? Qt.alpha(theme.colors.selection, 0.5) : "transparent"
    }
    Rectangle {
        anchors.left: parent.left
        width: 2
        height: parent.height
        visible: frame.selected
        color: theme.accent
    }

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: 6
        anchors.leftMargin: frame.row.child ? 30 : 10
        anchors.rightMargin: 14
        spacing: 2
        opacity: frame.row.read && !frame.row.open ? 0.45 : 1
    }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            frame.list.currentIndex = frame.index
            frame.list.moved()
            frame.list.picked()
            frame.list.chosen()
            if (mouse.button === Qt.RightButton)
                frame.list.menuAsked(frame.index, frame.mapToItem(null, mouse.x, mouse.y))
        }
        onDoubleClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                backend.activate(frame.list.pane, frame.index)
        }
    }
}
