import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "format.js" as Format

// A package and its advisories: one row when there is one, a row that unfolds
// when there are several. A network vendor's own advisory is a row by itself.
RowFrame {
    id: frame
    readonly property bool folded: frame.row.group && !frame.row.open

    RowLayout {
        Layout.fillWidth: true
        spacing: 8

        Label {
            text: frame.row.child ? "└" : frame.row.read ? "·" : "●"
            color: frame.row.child ? theme.colors.muted : theme.accent
            font.pixelSize: Math.round(11 * theme.textScale)
        }
        Badge {
            text: (frame.row.sev || "?").toUpperCase()
            fill: Format.severityColor(frame.row.rank || 0, theme.colors)
        }
        PlainLabel {
            visible: !frame.row.child
            text: frame.row.eco || ""
            color: theme.accent
            font.pixelSize: Math.round(11 * theme.textScale)
            font.bold: true
        }
        PlainLabel {
            Layout.fillWidth: true
            text: frame.row.child ? frame.row.id : frame.row.pkg || ""
            font.bold: !frame.row.child
        }
        Badge {
            visible: frame.row.watched === true
            text: qsTr("WATCHED")
            fill: theme.colors.cyan
        }
        Label {
            text: Format.span(backend.now - frame.row.t)
            color: theme.colors.muted
            font.pixelSize: Math.round(11 * theme.textScale)
        }
        Label {
            visible: frame.row.group
            text: frame.row.open ? "[-]"
                : frame.row.unread > 0 && frame.row.unread < frame.row.count
                    ? qsTr("[%1 new/%2]").arg(frame.row.unread).arg(frame.row.count)
                    : "[+" + frame.row.count + "]"
            color: theme.accent
            font.pixelSize: Math.round(11 * theme.textScale)
            font.bold: true
        }
    }

    PlainLabel {
        Layout.fillWidth: true
        visible: !frame.row.open
        text: frame.row.title
        wrapMode: Text.Wrap
        maximumLineCount: 2
    }

    // The folded row says how its advisories stand; a single one, its fix.
    PlainLabel {
        Layout.fillWidth: true
        font.pixelSize: Math.round(11 * theme.textScale)
        color: frame.row.vendor === true ? theme.colors.muted
             : (frame.row.group ? frame.row.unfixed > 0 : frame.row.fixed === "") ? theme.colors.red : theme.colors.muted
        // A vendor's advisory names its CVEs and whose it is.
        text: frame.row.vendor === true ? (frame.row.id !== "" ? frame.row.id + " · " : "") + frame.row.by
            : frame.row.group
            ? qsTr("%Ln advisories", "", frame.row.count) + " · "
              + (frame.row.unfixed > 0 ? qsTr("%Ln without a fix", "", frame.row.unfixed) : qsTr("all fixed"))
            : (frame.row.child ? "" : frame.row.id + " · ")
              + (frame.row.fixed !== "" ? qsTr("fixed in %1").arg(frame.row.fixed) : qsTr("no fix yet"))
    }
}
