import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "format.js" as Format

ApplicationWindow {
    id: win
    width: 1280
    height: 800
    minimumWidth: 640
    minimumHeight: 460
    visible: true
    title: "SecOps"
    color: theme.background
    font.family: "monospace"
    font.pixelSize: Math.round(13 * theme.textScale)

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Application.layoutDirection === Qt.RightToLeft
    // Wide enough for every pane at once; narrower, one pane shows and the
    // tabs pick which.
    // Three columns need room for their text, and larger text needs more.
    readonly property bool wide: width >= 1100 * theme.textScale
    // The pane the keyboard is in.
    property string pane: "news"
    // Wide, the third column is one of these at a time: the exploited CVEs
    // unless another was picked, which it then stays.
    property string side: "kev"
    readonly property var sides: ["kev", "intel", "ctf"]
    readonly property var sideTabs: [
        { name: "kev", label: qsTr("KEV") },
        { name: "intel", label: qsTr("INTEL") },
        { name: "ctf", label: qsTr("CTF") }
    ]
    // What is unread in each, said beside its name while another shows.
    readonly property var sideUnread: ({ kev: backend.unreadKev })
    onPaneChanged: if (sides.indexOf(pane) >= 0) side = pane
    // A click on a name in the third column's title. The click also reaches
    // the pane under it, which takes the keyboard; this is said after.
    function pick(name) { Qt.callLater(function() { win.pane = name }) }
    readonly property var panes: ["news", "vulns", "kev", "intel", "ctf"]
    readonly property var lists: ({ news: newsList, vulns: vulnList, kev: kevList, ctf: ctfList })
    // Single keys are off while a text field has the keyboard, or typing a Q
    // into the search would quit.
    readonly property bool typing: searchField.activeFocus || filters.opened || sources.opened
    readonly property bool keys: !typing && !help.opened && !detail.opened && !rowMenu.opened
    // What was just done, said beside the keys for a moment.
    property string said
    readonly property bool searching: backend.search !== ""

    // The row under the keyboard is marked only once a key or a click has
    // chosen one, and until the window has rested: a list that is only being
    // read shows every row alike, read or not.
    property bool cursor: false
    property int restAfter: 60000
    function wake() {
        cursor = true
        rest.restart()
    }
    function go(name) {
        pane = name
        wake()
    }
    function step(by) {
        wake()
        const next = panes[(panes.indexOf(pane) + by + panes.length) % panes.length]
        // Wide, coming into the third column lands on the pane it shows.
        pane = wide && sides.indexOf(pane) < 0 && sides.indexOf(next) >= 0 ? side : next
    }
    function act(how) {
        const list = lists[pane]
        if (how === "open" && pane === "intel")
            return backend.openSite("intel")
        if (!list || list.count === 0)
            return
        // With no cursor showing, a key first shows where it is: nothing is
        // opened or marked on a row that was not seen to be chosen.
        const unseen = !cursor
        wake()
        if (unseen && how !== "first" && how !== "last")
            return
        if (how === "open")
            backend.activate(pane, list.currentIndex)
        else if (how === "browser")
            backend.openInBrowser(pane, list.currentIndex)
        else if (how === "detail")
            backend.showDetail(pane, list.currentIndex)
        else if (how === "read")
            backend.toggleRead(pane, list.currentIndex)
        else if (how === "link" || how === "cve")
            win.copy(how, pane, list.currentIndex)
        else if (how === "down")
            list.incrementCurrentIndex()
        else if (how === "up")
            list.decrementCurrentIndex()
        else if (how === "first")
            list.currentIndex = 0
        else if (how === "last")
            list.currentIndex = list.count - 1
        list.moved()
    }
    function say(what) {
        said = what
        if (what !== "")
            quiet.restart()
    }
    function copy(what, pane, index) {
        const copied = what === "cve" ? backend.copyCve(pane, index) : backend.copyLink(pane, index)
        say(copied !== "" ? qsTr("Copied %1").arg(copied)
          : what === "cve" ? qsTr("This row names no CVE") : qsTr("This row has no link"))
    }
    // `at` is where in the window the click was.
    function menu(pane, index, at) {
        rowMenu.pane = pane
        rowMenu.index = index
        rowMenu.row = backend[pane].get(index)
        rowMenu.cve = backend.cveAt(pane, index)
        rowMenu.popup(Overlay.overlay, Math.min(at.x, win.width - rowMenu.width - 8), Math.min(at.y, win.height - rowMenu.height - 8))
    }
    function emptyText(what, total) {
        if (win.searching)
            return qsTr("nothing matches “%1”").arg(backend.search)
        if (total === 0 && backend.busy)
            return qsTr("fetching…")
        if (backend.unreadOnly && total !== 0)
            return qsTr("nothing unread")
        return what
    }
    function levelColor(level) {
        return level === "green" ? theme.colors.green : level === "yellow" ? theme.colors.yellow
             : level === "orange" ? theme.colors.orange : level === "red" ? theme.colors.red : theme.colors.muted
    }
    // The language is handed in so the number is written again when it changes.
    function number(n, language) {
        return Number(n).toLocaleString(Qt.locale(), "f", 0)
    }

    // The clock behind "3h ago" runs while the window has the keyboard.
    Binding { target: backend; property: "active"; value: win.active }

    Shortcut { sequence: "?"; enabled: !win.typing; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: win.keys; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; enabled: win.keys; onActivated: win.act("read") }
    Shortcut { sequences: ["Return", "Enter"]; enabled: win.keys; onActivated: win.act("open") }
    Shortcut { sequence: "O"; enabled: win.keys; onActivated: win.act("browser") }
    Shortcut { sequence: "D"; enabled: win.keys; onActivated: win.act("detail") }
    Shortcut { sequence: "C"; enabled: win.keys; onActivated: win.act("link") }
    Shortcut { sequence: "Shift+C"; enabled: win.keys; onActivated: win.act("cve") }
    // Not a poll: it runs once, to take a message away again.
    Timer { id: quiet; interval: 4000; onTriggered: win.said = "" }
    // Nor this: once, after the last key or click, to take the cursor away.
    Timer { id: rest; interval: win.restAfter; onTriggered: win.cursor = false }
    Shortcut { sequences: ["Down", "J"]; enabled: win.keys; onActivated: win.act("down") }
    Shortcut { sequences: ["Up", "K"]; enabled: win.keys; onActivated: win.act("up") }
    Shortcut { sequences: ["Home", "G"]; enabled: win.keys; onActivated: win.act("first") }
    Shortcut { sequences: ["End", "Shift+G"]; enabled: win.keys; onActivated: win.act("last") }
    Shortcut { sequences: ["Tab", "Right", "L"]; enabled: win.keys; onActivated: win.step(1) }
    Shortcut { sequences: ["Shift+Tab", "Left", "H"]; enabled: win.keys; onActivated: win.step(-1) }
    Shortcut { sequence: "1"; enabled: win.keys; onActivated: win.go("news") }
    Shortcut { sequence: "2"; enabled: win.keys; onActivated: win.go("vulns") }
    Shortcut { sequence: "3"; enabled: win.keys; onActivated: win.go("kev") }
    Shortcut { sequence: "4"; enabled: win.keys; onActivated: win.go("intel") }
    Shortcut { sequence: "5"; enabled: win.keys; onActivated: win.go("ctf") }
    Shortcut { sequence: "A"; enabled: win.keys; onActivated: backend.markAllRead(win.pane) }
    Shortcut { sequence: "Shift+A"; enabled: win.keys; onActivated: backend.markEverythingRead() }
    Shortcut { sequence: "U"; enabled: win.keys; onActivated: backend.toggleUnreadOnly() }
    Shortcut { sequences: ["R", "F5"]; enabled: win.keys; onActivated: backend.refresh() }
    Shortcut { sequence: "F"; enabled: win.keys; onActivated: filters.open() }
    Shortcut { sequence: "S"; enabled: win.keys; onActivated: sources.open() }
    Shortcut { sequences: ["/", "Ctrl+F"]; enabled: win.keys; onActivated: searchField.forceActiveFocus() }
    Shortcut {
        sequence: "Escape"
        enabled: win.keys && win.searching
        onActivated: searchField.text = ""
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        id: root
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            // The prompt, what is new, the threat level and the search.
            RowLayout {
                Layout.fillWidth: true
                spacing: 16

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    // A shell prompt reads left to right in every language.
                    RowLayout {
                        spacing: 0
                        LayoutMirroring.enabled: false
                        layoutDirection: Qt.LeftToRight
                        Label { text: "root@secops"; font.bold: true; color: theme.colors.green }
                        Label { text: ":~$ brief" }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 0

                        // What the user said to watch for comes first.
                        Label {
                            objectName: "watched"
                            visible: backend.watched > 0
                            text: qsTr("%Ln on your watchlist", "", backend.watched) + " · "
                            font.pixelSize: Math.round(11 * theme.textScale)
                            font.bold: true
                            color: theme.colors.cyan
                        }
                        Label {
                            objectName: "status"
                            Layout.fillWidth: true
                            text: qsTr("%Ln new in 24h", "", backend.fresh) + " · "
                                  + qsTr("%Ln KEV added this week", "", backend.kevWeek) + " · "
                                  + qsTr("%1 in the catalog").arg(win.number(backend.kevTotal, translator.language))
                                  + (backend.busy ? " · " + qsTr("updating…") : "")
                            font.pixelSize: Math.round(11 * theme.textScale)
                            color: theme.colors.muted
                            elide: Text.ElideRight
                        }
                    }
                }
                // For the mouse: everything read at once, while anything is not.
                Chip {
                    objectName: "readAll"
                    visible: backend.unreadNews + backend.unreadVulns + backend.unreadKev > 0
                    label: "✓ " + qsTr("mark all read")
                    flag: false
                    onClicked: backend.markEverythingRead()
                }
                // What the threat intel comes to, when its pane is not the
                // one showing: the botnet servers up, beside the level.
                Label {
                    objectName: "botnets"
                    visible: win.wide && backend.botnets >= 0
                    text: "C2 " + qsTr("%1 up").arg(backend.botnets)
                    font.pixelSize: Math.round(11 * theme.textScale)
                    font.bold: true
                    color: backend.botnets > 0 ? theme.colors.orange : theme.colors.green
                }
                Label {
                    objectName: "level"
                    text: "● " + (backend.infocon === "" ? "…" : backend.infocon.toUpperCase())
                    font.bold: true
                    color: win.levelColor(backend.infocon)
                }
                TextField {
                    id: searchField
                    objectName: "search"
                    // Narrower in a narrow window, which has the button beside it to fit.
                    Layout.preferredWidth: Math.min(Math.round(260 * theme.textScale), Math.round(win.width * 0.3))
                    placeholderText: qsTr("Search  /")
                    Material.roundedScale: theme.radius
                    onTextChanged: backend.search = text
                    // Return keeps the search and hands the keyboard back to
                    // the lists; Escape drops it as well.
                    onAccepted: root.forceActiveFocus()
                    Keys.onEscapePressed: { text = ""; root.forceActiveFocus() }
                }
            }

            // The store could not be opened: nothing can be kept, so say so.
            Label {
                Layout.fillWidth: true
                visible: backend.storeError !== ""
                text: qsTr("Nothing can be saved: %1").arg(backend.storeError)
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: theme.colors.red
            }

            // One tab a pane, when the window is too narrow for all of them.
            RowLayout {
                Layout.fillWidth: true
                visible: !win.wide
                spacing: 6

                Repeater {
                    model: [
                        { pane: "news", label: qsTr("NEWS"), unread: backend.unreadNews },
                        { pane: "vulns", label: qsTr("VULNS"), unread: backend.unreadVulns },
                        { pane: "kev", label: qsTr("KEV"), unread: backend.unreadKev },
                        { pane: "intel", label: qsTr("INTEL"), unread: 0 },
                        { pane: "ctf", label: qsTr("CTF"), unread: 0 }
                    ]
                    delegate: Rectangle {
                        id: tab
                        required property var modelData
                        readonly property bool on: win.pane === modelData.pane
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        implicitHeight: tabLabel.implicitHeight + 14
                        radius: Math.min(4, theme.radius)
                        color: on ? theme.accent : Qt.alpha(theme.colors.selection, 0.6)

                        Label {
                            id: tabLabel
                            anchors.centerIn: parent
                            width: parent.width - 8
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: tab.modelData.unread > 0 ? tab.modelData.label + " " + tab.modelData.unread
                                                           : tab.modelData.label
                            font.bold: tab.on
                            font.pixelSize: Math.round(12 * theme.textScale)
                            color: tab.on ? theme.accentForeground : theme.colors.muted
                        }
                        TapHandler { onTapped: win.pane = tab.modelData.pane }
                    }
                }
            }

            // The panes. Wide, they stand in three columns, each the height
            // of the window: headlines, advisories, and a third that is the
            // exploited CVEs, the threat intel or the CTFs, whichever its
            // title was last told. Narrow, each fills the board and only the
            // tab's shows. They are
            // placed by hand because the same five serve both arrangements,
            // and a position set by x is not mirrored for right-to-left
            // languages by itself, hence place().
            Item {
                id: board
                Layout.fillWidth: true
                Layout.fillHeight: true

                readonly property int gap: 16
                readonly property real first: Math.floor((width - 2 * gap) * 0.38)
                readonly property real other: Math.floor((width - 2 * gap - first) / 2)
                function place(x, w) { return win.rightToLeft ? width - x - w : x }

                BriefPane {
                    id: newsPane
                    objectName: "newsPane"
                    label: qsTr("HEADLINES")
                    note: backend.headlinesShown === backend.headlines
                          ? qsTr("%Ln items", "", backend.headlines)
                          : qsTr("%1 of %2").arg(backend.headlinesShown).arg(backend.headlines)
                    current: win.pane === "news"
                    onPicked: win.pane = "news"
                    visible: win.wide || current
                    x: win.wide ? board.place(0, width) : 0
                    width: win.wide ? board.first : board.width
                    height: board.height

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 8

                        Flow {
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: backend.topicNames
                                delegate: Chip {
                                    required property string modelData
                                    label: modelData
                                    on: backend.topics.indexOf(modelData) >= 0
                                    onClicked: backend.toggleTopic(modelData)
                                }
                            }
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
                            Chip {
                                label: qsTr("+ word")
                                flag: false
                                tint: theme.colors.cyan
                                onClicked: filters.open()
                            }
                        }
                        RowList {
                            id: newsList
                            objectName: "newsList"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            pane: "news"
                            cursor: win.cursor
                            onChosen: win.wake()
                            current: newsPane.current
                            model: backend.news
                            delegate: NewsRow { }
                            onPicked: win.pane = "news"
                            onMenuAsked: (index, at) => win.menu("news", index, at)
                            emptyText: win.emptyText(backend.headlines === 0 ? qsTr("no headlines yet")
                                                                             : qsTr("no headlines match these topics"),
                                                     backend.headlines)
                        }
                    }
                }

                BriefPane {
                    id: vulnPane
                    objectName: "vulnPane"
                    label: qsTr("ADVISORIES")
                    // Whose advisories these are: GitHub's, and those of the vendors turned on.
                    readonly property bool vendors: backend.ecosystemList.some(
                        entry => entry.vendor && backend.ecosystems.indexOf(entry.eco) >= 0)
                    note: vendors ? "GitHub · " + qsTr("vendors") : "GitHub"
                    current: win.pane === "vulns"
                    onPicked: win.pane = "vulns"
                    visible: win.wide || current
                    x: win.wide ? board.place(board.first + board.gap, width) : 0
                    width: win.wide ? board.other : board.width
                    height: board.height

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 8

                        Flow {
                            Layout.fillWidth: true
                            spacing: 6

                            // Every ecosystem, and the vendors that are turned
                            // on; the rest of those are in the filters.
                            Repeater {
                                model: backend.ecosystemList
                                delegate: Chip {
                                    required property var modelData
                                    objectName: "chip-" + modelData.eco
                                    visible: !modelData.vendor || on
                                    label: modelData.label.toLowerCase()
                                    on: backend.ecosystems.indexOf(modelData.eco) >= 0
                                    tint: modelData.vendor ? theme.colors.magenta : theme.accent
                                    onClicked: backend.toggleEcosystem(modelData.eco)
                                }
                            }
                            Chip {
                                objectName: "chip-vendors"
                                label: qsTr("+ vendor")
                                flag: false
                                tint: theme.colors.magenta
                                onClicked: filters.open()
                            }
                            Chip {
                                label: qsTr("medium+low")
                                on: backend.allSeverities
                                tint: theme.colors.yellow
                                onClicked: backend.toggleAllSeverities()
                            }
                        }
                        RowList {
                            id: vulnList
                            objectName: "vulnList"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            pane: "vulns"
                            cursor: win.cursor
                            onChosen: win.wake()
                            current: vulnPane.current
                            model: backend.vulns
                            delegate: VulnRow { }
                            onPicked: win.pane = "vulns"
                            onMenuAsked: (index, at) => win.menu("vulns", index, at)
                            emptyText: win.emptyText(backend.ecosystems.length === 0 ? qsTr("pick an ecosystem or a vendor above")
                                                                                     : qsTr("no advisories to show"),
                                                     backend.ecosystems.length)
                        }
                    }
                }

                BriefPane {
                    id: ctfPane
                    objectName: "ctfPane"
                    label: qsTr("UPCOMING CTFs")
                    note: "CTFtime"
                    current: win.pane === "ctf"
                    onPicked: win.pane = "ctf"
                    tabs: win.wide ? win.sideTabs : []
                    unread: win.sideUnread
                    tab: "ctf"
                    onTabPicked: name => win.pick(name)
                    visible: win.wide ? win.side === "ctf" : current
                    x: kevPane.x
                    width: kevPane.width
                    height: board.height

                    RowList {
                        id: ctfList
                        objectName: "ctfList"
                        anchors.fill: parent
                        pane: "ctf"
                        cursor: win.cursor
                        onChosen: win.wake()
                        current: ctfPane.current
                        model: backend.ctf
                        delegate: CtfRow { }
                        onPicked: win.pane = "ctf"
                        onMenuAsked: (index, at) => win.menu("ctf", index, at)
                        emptyText: win.emptyText(qsTr("no CTFs in the next two weeks"), 0)
                    }
                }

                BriefPane {
                    id: kevPane
                    objectName: "kevPane"
                    label: qsTr("EXPLOITED IN THE WILD")
                    note: "CISA KEV"
                    current: win.pane === "kev"
                    onPicked: win.pane = "kev"
                    tabs: win.wide ? win.sideTabs : []
                    unread: win.sideUnread
                    tab: "kev"
                    onTabPicked: name => win.pick(name)
                    visible: win.wide ? win.side === "kev" : current
                    x: win.wide ? board.place(board.first + board.other + 2 * board.gap, width) : 0
                    width: win.wide ? board.width - board.first - board.other - 2 * board.gap : board.width
                    height: board.height

                    RowList {
                        id: kevList
                        objectName: "kevList"
                        anchors.fill: parent
                        pane: "kev"
                        cursor: win.cursor
                        onChosen: win.wake()
                        current: kevPane.current
                        model: backend.kev
                        delegate: KevRow { }
                        onPicked: win.pane = "kev"
                        onMenuAsked: (index, at) => win.menu("kev", index, at)
                        emptyText: win.emptyText(qsTr("nothing added in the last three months"), backend.kevTotal)
                    }
                }

                BriefPane {
                    id: intelPane
                    objectName: "intelPane"
                    label: qsTr("THREAT INTEL")
                    note: "SANS ISC · abuse.ch"
                    current: win.pane === "intel"
                    onPicked: win.pane = "intel"
                    tabs: win.wide ? win.sideTabs : []
                    unread: win.sideUnread
                    tab: "intel"
                    onTabPicked: name => win.pick(name)
                    visible: win.wide ? win.side === "intel" : current
                    x: kevPane.x
                    width: kevPane.width
                    height: board.height

                    ColumnLayout {
                        id: intelColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Stat {
                                label: qsTr("INFOCON")
                                value: backend.infocon === "" ? "…" : backend.infocon.toUpperCase()
                                tint: win.levelColor(backend.infocon)
                            }
                            Stat {
                                label: qsTr("BOTNET C2")
                                value: backend.botnets < 0 ? "…" : qsTr("%1 up").arg(backend.botnets)
                                tint: backend.botnets > 0 ? theme.colors.orange : theme.colors.green
                            }
                        }
                        Label {
                            Layout.fillWidth: true
                            text: backend.ports.length > 0 ? qsTr("most attacked ports on %1").arg(backend.portsDate)
                                                           : qsTr("no port ranks yet")
                            font.pixelSize: Math.round(11 * theme.textScale)
                            color: theme.colors.muted
                            elide: Text.ElideRight
                        }
                        Repeater {
                            model: backend.ports
                            delegate: RowLayout {
                                id: bar
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 8

                                Label {
                                    Layout.preferredWidth: Math.round(48 * theme.textScale)
                                    horizontalAlignment: Text.AlignRight
                                    text: bar.modelData.port
                                    font.bold: true
                                    color: theme.accent
                                }
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 10
                                    color: Qt.alpha(theme.colors.muted, 0.15)

                                    Rectangle {
                                        anchors.left: parent.left
                                        width: Math.max(2, parent.width * bar.modelData.share)
                                        height: parent.height
                                        color: Qt.alpha(theme.accent, 0.7)
                                    }
                                }
                                Label {
                                    Layout.preferredWidth: Math.round(44 * theme.textScale)
                                    horizontalAlignment: Text.AlignRight
                                    text: Format.compact(bar.modelData.records)
                                    font.pixelSize: Math.round(11 * theme.textScale)
                                    color: theme.colors.muted
                                }
                            }
                        }
                    }
                }
            }

            // Which sources could not be read, when any could not.
            Label {
                objectName: "problems"
                Layout.fillWidth: true
                visible: backend.problems.length > 0
                text: backend.problems.join(" · ")
                textFormat: Text.PlainText
                font.pixelSize: Math.round(11 * theme.textScale)
                color: theme.colors.red
                elide: Text.ElideRight
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 16

            KeyBar {
                objectName: "keys"
                Layout.fillWidth: true
                entries: [
                    { name: "help", keys: "?", label: qsTr("shortcuts"), run: function() { help.open() } },
                    { name: "filters", keys: "F", label: qsTr("filters"), run: function() { filters.open() } },
                    { name: "sources", keys: "S", label: qsTr("sources"), run: function() { sources.open() } },
                    { name: "unread", keys: "U", label: qsTr("unread only"), on: backend.unreadOnly,
                      run: function() { backend.toggleUnreadOnly() } },
                    { name: "refresh", keys: "R", label: backend.busy ? qsTr("fetching…") : qsTr("fetch"),
                      run: function() { backend.refresh() } },
                    { name: "read", keys: "A", label: qsTr("mark pane read"),
                      run: function() { backend.markAllRead(win.pane) } },
                    { name: "readAll", keys: "⇧A", label: qsTr("mark all read"),
                      run: function() { backend.markEverythingRead() } }
                ]
            }
            // A newer version, to click through to.
            PlainLabel {
                objectName: "newer"
                Layout.alignment: Qt.AlignTop
                visible: backend.newer !== "" && win.said === ""
                // The launcher keeps to the file it was given, so a newer
                // one has to be put there too.
                text: backend.pinned ? qsTr("SecOps %1 is out · run the new file with --install").arg(backend.newer)
                                     : qsTr("SecOps %1 is out").arg(backend.newer)
                font.pixelSize: Math.round(11 * theme.textScale)
                font.bold: true
                color: theme.accent
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: backend.openRelease() }
            }
            PlainLabel {
                objectName: "said"
                Layout.maximumWidth: Math.round(420 * theme.textScale)
                Layout.alignment: Qt.AlignTop
                visible: text !== ""
                text: win.said
                elide: Text.ElideMiddle
                font.pixelSize: Math.round(11 * theme.textScale)
                color: theme.colors.green
            }
            }
        }
    }

    // The filters, for the keyboard: the same switches the chips are, and
    // the one place a word is added.
    Dialog {
        id: filters
        objectName: "filters"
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
        onClosed: root.forceActiveFocus()

        // In a low window the filters scroll rather than run off its edge.
        Flickable {
            id: filterScroll
            implicitWidth: 520
            implicitHeight: Math.min(filterColumn.implicitHeight, win.height - 170)
            contentHeight: filterColumn.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: filterScroll.contentHeight > filterScroll.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }

            ColumnLayout {
                id: filterColumn
                width: filterScroll.width - (filterScroll.contentHeight > filterScroll.height ? 14 : 0)
                spacing: 12
                // A dialog does not inherit the window's mirroring.
                LayoutMirroring.enabled: win.rightToLeft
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

    SourcesDialog {
        id: sources
        objectName: "sources"
        rightToLeft: win.rightToLeft
        room: win.height
        onClosed: root.forceActiveFocus()
    }

    // What a right click on a row offers: everything the keys do to a row.
    Menu {
        id: rowMenu
        objectName: "rowMenu"
        property string pane
        property int index: -1
        property var row: ({})
        property string cve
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
        onClosed: root.forceActiveFocus()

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
            onTriggered: win.copy("link", rowMenu.pane, rowMenu.index)
        }
        MenuRow {
            objectName: "menuCve"
            text: qsTr("Copy %1").arg(rowMenu.cve)
            shown: rowMenu.cve !== ""
            onTriggered: win.copy("cve", rowMenu.pane, rowMenu.index)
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

    CveDetail {
        id: detail
        objectName: "detail"
        rightToLeft: win.rightToLeft
        onClosed: root.forceActiveFocus()
    }
    // The backend says which CVE is shown, so a click and a key open it alike.
    Connections {
        target: backend
        function onDetailChanged() {
            if (backend.detail.cve !== undefined)
                detail.open()
            else
                detail.close()
        }
    }

    Popup {
        id: help
        objectName: "help"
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
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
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
}
