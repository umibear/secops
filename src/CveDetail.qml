import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "format.js" as Format

// Everything the app knows about one CVE: its entry in CISA's catalog, how
// likely FIRST's EPSS holds its exploitation, and each place it was named,
// to open from here.
Popup {
    id: detail

    // Mirrored by hand: a popup does not inherit the window's mirroring.
    property bool rightToLeft: false
    readonly property var cve: backend.detail
    readonly property bool known: cve.cve !== undefined
    readonly property var kev: cve.kev || ({})
    readonly property var epss: cve.epss || ({})
    readonly property var links: cve.links || []
    // The link the keyboard is on.
    property int current: 0
    // Whether the CVE's id was just copied, which the last line then says.
    property bool copied: false

    function move(by) {
        current = Math.max(0, Math.min(links.length - 1, current + by))
        linkList.positionViewAtIndex(current, ListView.Contain)
    }
    // Cut, not rounded: a score just under the top is not "more than 100%".
    function percent(part) {
        return Number(Math.floor(part * 1000) / 10).toLocaleString(Qt.locale(), "f", 1)
    }

    anchors.centerIn: Overlay.overlay
    width: Math.min(Math.round(680 * theme.textScale), Overlay.overlay ? Overlay.overlay.width - 32 : 680)
    modal: true
    focus: true
    padding: 24
    Overlay.modal: Rectangle { color: Qt.alpha(theme.background, 0.75) }
    background: Rectangle {
        color: theme.background
        border.color: theme.colors.selection
        radius: theme.radius
    }
    onOpened: { current = 0; copied = false }
    onClosed: backend.closeDetail()

    ColumnLayout {
        anchors.fill: parent
        spacing: 10
        LayoutMirroring.enabled: detail.rightToLeft
        LayoutMirroring.childrenInherit: true

        // While the details are open the keys move among their links. They
        // live in here because a modal popup stops the window's own shortcuts.
        Shortcut { sequences: ["Down", "J"]; enabled: detail.opened; onActivated: detail.move(1) }
        Shortcut { sequences: ["Up", "K"]; enabled: detail.opened; onActivated: detail.move(-1) }
        Shortcut {
            sequences: ["Return", "Enter", "O"]
            enabled: detail.opened
            onActivated: backend.openDetailLink(detail.current)
        }
        Shortcut { sequences: ["D", "Q"]; enabled: detail.opened; onActivated: detail.close() }
        Shortcut { sequences: ["C", "Shift+C"]; enabled: detail.opened; onActivated: detail.copied = backend.copyDetailCve() !== "" }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            PlainLabel {
                objectName: "detailCve"
                text: detail.known ? detail.cve.cve : ""
                color: theme.colors.red
                font.bold: true
                font.pixelSize: Math.round(18 * theme.textScale)
            }
            Badge {
                visible: detail.kev.title !== undefined
                text: qsTr("EXPLOITED")
                fill: theme.colors.red
            }
            Badge {
                visible: detail.kev.ransom === true
                text: qsTr("RANSOMWARE")
                fill: theme.colors.orange
            }
            Item { Layout.fillWidth: true }
        }

        // What CISA's catalog says, when the CVE is in it.
        ColumnLayout {
            Layout.fillWidth: true
            visible: detail.kev.title !== undefined
            spacing: 6

            PlainLabel {
                Layout.fillWidth: true
                text: (detail.kev.vendor || "") + " " + (detail.kev.product || "")
                font.bold: true
            }
            PlainLabel {
                objectName: "detailAbout"
                Layout.fillWidth: true
                visible: text !== ""
                text: detail.kev.about || detail.kev.title || ""
                wrapMode: Text.Wrap
                elide: Text.ElideNone
            }
            PlainLabel {
                Layout.fillWidth: true
                visible: (detail.kev.action || "") !== ""
                text: detail.kev.action || ""
                color: theme.colors.muted
                wrapMode: Text.Wrap
                elide: Text.ElideNone
                font.pixelSize: Math.round(11 * theme.textScale)
            }
            PlainLabel {
                Layout.fillWidth: true
                text: qsTr("added %1").arg(detail.kev.added || "")
                      + ((detail.kev.due || "") !== "" ? " · " + qsTr("patch by %1").arg(detail.kev.due) : "")
                color: theme.colors.yellow
                font.pixelSize: Math.round(11 * theme.textScale)
            }
        }

        // FIRST's estimate. It is asked for when the details open, so the
        // line says where that stands.
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                // Whose estimate it is, as FIRST asks of what shows one.
                text: "FIRST EPSS"
                color: theme.colors.muted
                font.bold: true
                font.pixelSize: Math.round(11 * theme.textScale)
            }
            PlainLabel {
                objectName: "detailEpss"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                elide: Text.ElideNone
                font.pixelSize: Math.round(11 * theme.textScale)
                color: detail.epss.state === "known" ? theme.foreground : theme.colors.muted
                text: {
                    // The language is read so the numbers are written again when it changes.
                    const language = translator.language
                    switch (detail.epss.state) {
                    case "known":
                        return qsTr("%1% likely to be exploited in the next 30 days, more than %2% of CVEs")
                                   .arg(detail.percent(detail.epss.score)).arg(detail.percent(detail.epss.percentile))
                               + (detail.epss.date ? " · " + detail.epss.date : "")
                    case "asking": return qsTr("asking FIRST…")
                    case "unknown": return qsTr("FIRST has no score for it")
                    case "failed": return qsTr("FIRST did not answer")
                    case "waiting": return qsTr("FIRST asked us to slow down")
                    default: return qsTr("not fetched yet")
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: theme.colors.selection }

        ListView {
            id: linkList
            objectName: "detailLinks"
            Layout.fillWidth: true
            implicitHeight: Math.min(contentHeight, Math.round(260 * theme.textScale))
            clip: true
            model: detail.links
            boundsBehavior: Flickable.StopAtBounds

            delegate: Item {
                id: link
                required property var modelData
                required property int index
                readonly property bool selected: index === detail.current

                width: linkList.width
                height: line.implicitHeight + 10

                Rectangle {
                    anchors.fill: parent
                    radius: Math.min(4, theme.radius)
                    color: link.selected ? theme.colors.selection
                         : hover.hovered ? Qt.alpha(theme.colors.selection, 0.5) : "transparent"
                }
                RowLayout {
                    id: line
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 8

                    PlainLabel {
                        Layout.preferredWidth: Math.round(76 * theme.textScale)
                        text: link.modelData.kind === "nvd" ? "NVD" : link.modelData.source
                        color: link.modelData.kind === "advisory" ? Format.severityColor(link.modelData.rank, theme.colors)
                             : link.modelData.tint ? theme.colors[link.modelData.tint] || theme.foreground : theme.accent
                        font.bold: true
                        font.pixelSize: Math.round(11 * theme.textScale)
                    }
                    PlainLabel {
                        Layout.fillWidth: true
                        text: link.modelData.kind === "nvd" ? qsTr("The record in the National Vulnerability Database")
                            : link.modelData.vendor === true ? link.modelData.pkg + " · " + link.modelData.title
                            : link.modelData.kind === "advisory"
                              ? link.modelData.pkg + " · " + (link.modelData.fixed !== "" ? qsTr("fixed in %1").arg(link.modelData.fixed) : qsTr("no fix yet"))
                                + " · " + link.modelData.title
                            : link.modelData.title
                    }
                    Label {
                        visible: link.modelData.t !== undefined
                        text: link.modelData.t !== undefined ? Format.span(backend.now - link.modelData.t) : ""
                        color: theme.colors.muted
                        font.pixelSize: Math.round(11 * theme.textScale)
                    }
                }
                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler {
                    onTapped: {
                        detail.current = link.index
                        backend.openDetailLink(link.index)
                    }
                }
            }
        }

        Label {
            Layout.fillWidth: true
            objectName: "detailKeys"
            text: detail.copied ? qsTr("Copied %1").arg(detail.known ? detail.cve.cve : "")
                                : qsTr("Return opens the link · C copies the CVE's id · Esc closes")
            color: theme.colors.muted
            font.pixelSize: Math.round(11 * theme.textScale)
        }
    }
}
