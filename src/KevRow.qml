import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "format.js" as Format

// A CVE that is being exploited: what it is in, and the date to patch by.
RowFrame {
    id: frame

    RowLayout {
        Layout.fillWidth: true
        spacing: 8

        Label {
            text: frame.row.read ? "·" : "●"
            color: theme.accent
            font.pixelSize: Math.round(11 * theme.textScale)
        }
        PlainLabel {
            text: frame.row.cve
            color: theme.colors.red
            font.bold: true
        }
        Badge {
            visible: frame.row.ransom
            text: qsTr("RANSOMWARE")
            fill: theme.colors.orange
        }
        Badge {
            visible: frame.row.watched === true
            text: qsTr("WATCHED")
            fill: theme.colors.cyan
        }
        Item { Layout.fillWidth: true }
        Label {
            text: "+" + Format.span(backend.now - frame.row.t)
            color: theme.colors.muted
            font.pixelSize: Math.round(11 * theme.textScale)
        }
    }
    PlainLabel {
        Layout.fillWidth: true
        text: frame.row.vendor + " " + frame.row.product
    }
    PlainLabel {
        Layout.fillWidth: true
        // The date first: it is what a long name would push off the line.
        text: frame.row.due !== "" ? qsTr("patch by %1").arg(frame.row.due) + " · " + frame.row.flaw : frame.row.flaw
        color: theme.colors.muted
        font.pixelSize: Math.round(11 * theme.textScale)
    }
}
