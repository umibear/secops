import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "format.js" as Format

// A CTF: when it starts, in this machine's time, or that it is on now.
RowFrame {
    id: frame
    readonly property bool live: frame.row.t <= backend.now && frame.row.finish > backend.now
    readonly property date start: new Date(frame.row.t * 1000)
    // The language is handed in so both are written again when it changes.
    readonly property string day: written("d MMM", translator.language)
    readonly property string hour: written("HH:mm", translator.language)
    function written(format, language) { return Qt.formatDateTime(start, format) }

    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        ColumnLayout {
            Layout.preferredWidth: Math.round(60 * theme.textScale)
            spacing: 0

            Label {
                text: frame.live ? qsTr("LIVE") : frame.day
                color: frame.live ? theme.colors.green : theme.accent
                font.pixelSize: Math.round(12 * theme.textScale)
                font.bold: true
            }
            Label {
                text: frame.live ? qsTr("now") : frame.hour
                color: theme.colors.muted
                font.pixelSize: Math.round(11 * theme.textScale)
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            PlainLabel {
                Layout.fillWidth: true
                text: frame.row.title
            }
            PlainLabel {
                Layout.fillWidth: true
                text: frame.row.format.toLowerCase() + " · " + (frame.row.onsite ? qsTr("onsite") : qsTr("online"))
                      + (frame.row.weight > 0 ? " · w" + frame.row.weight.toFixed(1) : "")
                color: theme.colors.muted
                font.pixelSize: Math.round(11 * theme.textScale)
            }
        }
        Label {
            visible: !frame.live
            text: qsTr("in %1").arg(Format.span(frame.row.t - backend.now))
            color: theme.colors.muted
            font.pixelSize: Math.round(11 * theme.textScale)
        }
    }
}
