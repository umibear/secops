import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "format.js" as Format

// A headline, or a thread of the oss-security list. A row that holds several
// threads unfolds into them.
RowFrame {
    id: frame

    RowLayout {
        Layout.fillWidth: true
        spacing: 6

        Label {
            text: frame.row.child ? "└" : frame.row.read ? "·" : "●"
            color: frame.row.child ? theme.colors.muted : theme.accent
            font.pixelSize: Math.round(11 * theme.textScale)
        }
        PlainLabel {
            visible: !frame.row.child
            text: frame.row.src || ""
            color: theme.colors[frame.row.tint] || theme.foreground
            font.pixelSize: Math.round(11 * theme.textScale)
            font.bold: true
        }
        Badge {
            visible: (frame.row.rank || 0) > 0
            text: ((frame.row.sev || "") + (frame.row.score ? " " + frame.row.score : "")).toUpperCase()
            fill: Format.severityColor(frame.row.rank || 0, theme.colors)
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
            visible: (frame.row.replies || 0) > 0
            text: qsTr("+%Ln replies", "", frame.row.replies || 0)
            color: theme.colors.muted
            font.pixelSize: Math.round(11 * theme.textScale)
        }
        Item { Layout.fillWidth: true }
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
        // A project's threads under one row: its name, how many, and the newest.
        text: !frame.row.group ? frame.row.title
            : frame.row.project + " · "
              + (frame.row.cves > 1 ? qsTr("%Ln CVEs", "", frame.row.cves) : qsTr("%Ln threads", "", frame.row.count))
              + " — " + frame.row.rest
        wrapMode: Text.Wrap
        maximumLineCount: 3
    }
}
