import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Logos.Controls
import Logos.Layouts
import Logos.Theme

// Settings > Intents (#612): what the chooser was told to remember, which
// installed app provides or uses which intent, and what was asked lately.
// One tab each. The shell's alone; no app sees any of it.
Item {
    id: root
    objectName: "intentsView"

    // [{ intent, requester, requesterLabel, provider, providerLabel, blocked, createdAt }]
    property var rules: []
    // [{ intent, providers: [{ label, kind }], users: [{ label, kind }] }], where
    // kind is "app" (a window), "module" (a background module) or "" (Basecamp)
    property var directory: []
    // [{ at, intent, requesterLabel, providerLabel, outcome, count }], newest
    // first; `count` is how many blocked requests in a row the entry stands for
    property var history: []

    signal revokeRequested(string intent, string requester)
    signal revokeAllRequested
    signal clearHistoryRequested

    // The text "Copy all" puts on the clipboard: one line per entry.
    readonly property string historyText: root.history.map(entry => d.historyLine(entry)).join("\n")

    // Remembered, at this app's rule for this intent, marked until another tab.
    function showRule(intent, requester) {
        tabs.currentIndex = 0;
        d.shownRule = intent + "\n" + requester;
        Qt.callLater(d.scrollToShownRule);
    }

    QtObject {
        id: d

        // The Directory's filter: "all", "app" or "module".
        property string directoryFilter: "all"

        // Each entry with only the parties the filter keeps; an entry with
        // none left goes.
        readonly property var shownDirectory: {
            if (d.directoryFilter === "all")
                return root.directory;
            const keep = party => party.kind === d.directoryFilter;
            return root.directory.map(entry => ({
                        intent: entry.intent,
                        providers: entry.providers.filter(keep),
                        users: entry.users.filter(keep)
                    })).filter(entry => entry.providers.length + entry.users.length > 0);
        }

        readonly property bool anyBlocked: root.rules.some(rule => rule.blocked)

        // "intent\nrequester" of the rule showRule() marks, or "".
        property string shownRule: ""

        function scrollToShownRule() {
            const card = rulesRepeater.itemAt(root.rules.findIndex(rule => rule.intent + "\n" + rule.requester === d.shownRule));
            const bar = rulesScroll.ScrollBar.vertical;
            if (card && bar && rulesColumn.height > 0)
                bar.position = Math.max(0, Math.min(card.y / rulesColumn.height, 1 - bar.size));
        }

        // Every request the history holds, a blocked run counted in full.
        readonly property int requestCount: root.history.reduce((sum, entry) => sum + (entry.count || 1), 0)

        // One pass, unlike chained arg(): a name that reads "%2" stays as it is.
        function fill(template, values) {
            return template.replace(/%([1-9])/g, (match, n) => n <= values.length ? values[n - 1] : match);
        }

        function day(date) {
            const when = new Date(date);
            return isNaN(when.getTime()) ? "" : when.toLocaleDateString(Qt.locale(), "d MMM yyyy");
        }

        function moment(date) {
            const when = new Date(date);
            return isNaN(when.getTime()) ? "" : when.toLocaleString(Qt.locale(), "d MMM, HH:mm");
        }

        function outcome(entry) {
            switch (entry.outcome) {
            case "chosen":
                return qsTr("%1, chosen").arg(entry.providerLabel);
            case "remembered":
                return qsTr("%1, by a remembered choice").arg(entry.providerLabel);
            case "blocked":
                return entry.count > 1 ? qsTr("Blocked ×%1").arg(entry.count) : qsTr("Blocked");
            case "cancelled":
                return qsTr("Cancelled");
            case "ended":
                return qsTr("Ended before a choice");
            default:
                return entry.outcome;
            }
        }

        function kindLabel(kind) {
            return kind === "app" ? qsTr("App") : kind === "module" ? qsTr("Background module") : "";
        }

        // "Wallet (App), Echo (Background module)"; Basecamp itself unmarked.
        function partiesLine(parties) {
            return parties.map(party => party.kind === "" ? party.label : d.fill(qsTr("%1 (%2)"), [party.label, d.kindLabel(party.kind)])).join(", ");
        }

        // What a card's copy button puts on the clipboard: the card as one line.
        function directoryLine(entry) {
            return [entry.intent, entry.providers.length > 0 ? qsTr("Provided by %1").arg(d.partiesLine(entry.providers)) : (d.directoryFilter === "all" ? qsTr("Nothing installed provides it") : ""), entry.users.length > 0 ? qsTr("Used by %1").arg(d.partiesLine(entry.users)) : ""].filter(part => part !== "").join(" · ");
        }

        readonly property string directoryEmpty: d.directoryFilter === "app" ? qsTr("No app provides or uses an intent.") : d.directoryFilter === "module" ? qsTr("No background module provides or uses an intent.") : qsTr("Nothing installed provides or uses an intent.")

        function historyLine(entry) {
            return [d.moment(entry.at), entry.requesterLabel, entry.intent, d.outcome(entry)].filter(part => part !== "").join(" · ");
        }
    }

    component Hint: LogosText {
        Layout.fillWidth: true
        font.pixelSize: Theme.typography.secondaryText
        color: Theme.palette.textTertiary
        wrapMode: Text.Wrap
    }

    // "Provided by" or "Used by", then each party, marked App or Background
    // module; Basecamp itself is neither, and unmarked. Wraps on a phone.
    component Parties: Flow {
        id: parties
        property string heading
        property var list: []
        property bool primary: true
        readonly property int textSize: primary ? Theme.typography.primaryText : Theme.typography.secondaryText
        readonly property color textColor: primary ? Theme.palette.textSecondary : Theme.palette.textTertiary
        Layout.fillWidth: true
        spacing: Theme.spacing.tiny
        visible: list.length > 0

        // Every item on a badge's height, so names and the heading share a line.
        LogosBadge {
            id: lineMetrics
            visible: false
            text: "App"
        }
        Item {
            implicitWidth: headingText.implicitWidth
            height: lineMetrics.implicitHeight

            LogosText {
                id: headingText
                anchors.verticalCenter: parent.verticalCenter
                text: parties.heading
                font.pixelSize: parties.textSize
                color: parties.textColor
            }
        }
        Repeater {
            model: parties.list

            delegate: Row {
                id: party
                required property var modelData
                required property int index
                height: lineMetrics.implicitHeight
                spacing: Theme.spacing.tiny

                LogosText {
                    anchors.verticalCenter: parent.verticalCenter
                    // A badge parts two names; without one, a comma does.
                    text: party.modelData.label + (party.modelData.kind === "" && party.index < parties.list.length - 1 ? "," : "")
                    font.pixelSize: parties.textSize
                    color: parties.textColor
                }
                LogosBadge {
                    objectName: "intents.party." + party.modelData.kind
                    anchors.verticalCenter: parent.verticalCenter
                    visible: party.modelData.kind !== ""
                    text: party.modelData.kind === "module" ? qsTr("Background module") : qsTr("App")
                    color: party.modelData.kind === "module" ? Theme.palette.textSecondary : Theme.palette.info
                }
            }
        }
    }

    // The DS copy button, with a 44 px hit area where touch needs one.
    component CardCopy: Item {
        id: cardCopy
        property alias value: copyButton.value
        property alias button: copyButton
        implicitWidth: Theme.touch ? Math.max(44, copyButton.width) : copyButton.width
        implicitHeight: Theme.touch ? Math.max(44, copyButton.height) : copyButton.height

        LogosCopyButton {
            id: copyButton
            anchors.centerIn: parent
        }
        MouseArea {
            anchors.fill: parent
            enabled: Theme.touch
            onClicked: copyButton.copy()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pageMargin(root.width)
        spacing: Theme.spacing.medium

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacing.tiny

            LogosText {
                Layout.fillWidth: true
                text: qsTr("Intents")
                font.pixelSize: Theme.typography.panelTitleText
                font.weight: Theme.typography.weightBold
                color: Theme.palette.text
                wrapMode: Text.Wrap
            }
            Hint {
                text: qsTr("When an app asks for something another app does, Basecamp asks you " + "which app answers. Here is what you told it to remember, and what " + "was asked, kept on this device only.")
            }
        }

        LogosTabBar {
            id: tabs
            objectName: "intents.tabs"
            Layout.fillWidth: true
            onCurrentIndexChanged: if (currentIndex !== 0)
                d.shownRule = ""

            LogosTabButton {
                objectName: "intents.tab.rules"
                // The full label where it fits; three tabs fit a phone with the short one.
                text: root.width < 360 ? qsTr("Choices") : qsTr("Remembered")
            }
            LogosTabButton {
                objectName: "intents.tab.directory"
                text: qsTr("Directory")
            }
            LogosTabButton {
                objectName: "intents.tab.history"
                text: qsTr("History")
            }
        }

        StackLayout {
            objectName: "intents.pages"
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: tabs.currentIndex

            // ── Remembered choices ────────────────────────────────────────
            LogosScrollView {
                id: rulesScroll
                contentWidth: availableWidth
                clip: true

                ColumnLayout {
                    id: rulesColumn
                    width: rulesScroll.availableWidth
                    spacing: Theme.spacing.small

                    Hint {
                        objectName: "intents.rules.empty"
                        // Empty state only: the tab name and the page text say the rest.
                        visible: root.rules.length === 0
                        text: qsTr("Nothing remembered. To skip the question next time, pick " + "“Always…” when Basecamp asks which app to use, or “Never…” " + "to stop an app asking.")
                    }
                    LogosButton {
                        objectName: "intents.revokeAll"
                        Layout.alignment: Qt.AlignRight
                        text: qsTr("Revoke all")
                        // Nothing to revoke: no button, the empty state says why.
                        visible: root.rules.length > 0
                        onClicked: revokeAllDialog.open()
                    }

                    Repeater {
                        id: rulesRepeater
                        model: root.rules

                        delegate: LogosFrame {
                            id: rule
                            required property var modelData
                            objectName: "intents.rule." + modelData.intent + "." + modelData.requester
                            Layout.fillWidth: true
                            borderColor: d.shownRule === modelData.intent + "\n" + modelData.requester ? Theme.palette.primary : Theme.palette.border

                            LogosItemLayout {
                                width: parent.width

                                LogosText {
                                    text: rule.modelData.intent
                                    font.family: Theme.typography.mono
                                    font.pixelSize: Theme.typography.primaryText
                                    color: Theme.palette.text
                                    wrapMode: Text.WrapAnywhere
                                }
                                LogosText {
                                    Layout.topMargin: Theme.spacing.tiny
                                    text: rule.modelData.blocked ? qsTr("%1 may not ask for this").arg(rule.modelData.requesterLabel) : d.fill(qsTr("%1 → %2"), [rule.modelData.requesterLabel, rule.modelData.providerLabel])
                                    font.pixelSize: Theme.typography.primaryText
                                    color: Theme.palette.textSecondary
                                    wrapMode: Text.Wrap
                                }
                                LogosText {
                                    text: qsTr("since %1").arg(d.day(rule.modelData.createdAt))
                                    font.pixelSize: Theme.typography.secondaryText
                                    color: Theme.palette.textTertiary
                                }

                                meta: LogosBadge {
                                    objectName: "intents.blocked." + rule.modelData.intent + "." + rule.modelData.requester
                                    visible: rule.modelData.blocked === true
                                    text: qsTr("Blocked")
                                    color: Theme.palette.error
                                }

                                trailing: LogosButton {
                                    objectName: "intents.revoke." + rule.modelData.intent + "." + rule.modelData.requester
                                    text: qsTr("Revoke")
                                    onClicked: root.revokeRequested(rule.modelData.intent, rule.modelData.requester)
                                }
                            }
                        }
                    }
                }
            }

            // ── Directory ─────────────────────────────────────────────────
            LogosScrollView {
                id: directoryScroll
                contentWidth: availableWidth
                clip: true

                ColumnLayout {
                    width: directoryScroll.availableWidth
                    spacing: Theme.spacing.small

                    // Apps have a window; background modules (core modules)
                    // don't. A DS radio group: 3f21d34 has no segmented control.
                    Flow {
                        objectName: "intents.directory.filter"
                        Layout.fillWidth: true
                        spacing: Theme.spacing.medium

                        Repeater {
                            model: [
                                {
                                    key: "all",
                                    text: qsTr("All")
                                },
                                {
                                    key: "app",
                                    text: qsTr("Apps")
                                },
                                {
                                    key: "module",
                                    text: qsTr("Background modules")
                                }
                            ]

                            delegate: LogosRadioButton {
                                required property var modelData
                                objectName: "intents.directory.filter." + modelData.key
                                text: modelData.text
                                checked: d.directoryFilter === modelData.key
                                onClicked: d.directoryFilter = modelData.key
                            }
                        }
                    }

                    Hint {
                        objectName: "intents.directory.hint"
                        visible: d.shownDirectory.length === 0
                        text: d.directoryEmpty
                    }

                    Repeater {
                        model: d.shownDirectory

                        delegate: LogosFrame {
                            id: entry
                            required property var modelData
                            objectName: "intents.directory." + modelData.intent
                            Layout.fillWidth: true

                            LogosItemLayout {
                                width: parent.width

                                LogosText {
                                    text: entry.modelData.intent
                                    font.family: Theme.typography.mono
                                    font.pixelSize: Theme.typography.primaryText
                                    color: Theme.palette.text
                                    wrapMode: Text.WrapAnywhere
                                }
                                Parties {
                                    objectName: "intents.directory.providers." + entry.modelData.intent
                                    Layout.topMargin: Theme.spacing.tiny
                                    heading: qsTr("Provided by")
                                    list: entry.modelData.providers
                                }
                                LogosText {
                                    // Only where nothing is hidden by the filter.
                                    visible: entry.modelData.providers.length === 0 && d.directoryFilter === "all"
                                    Layout.topMargin: Theme.spacing.tiny
                                    text: qsTr("Nothing installed provides it")
                                    font.pixelSize: Theme.typography.primaryText
                                    color: Theme.palette.textSecondary
                                    wrapMode: Text.Wrap
                                }
                                Parties {
                                    objectName: "intents.directory.users." + entry.modelData.intent
                                    heading: qsTr("Used by")
                                    list: entry.modelData.users
                                    primary: false
                                }

                                trailing: CardCopy {
                                    objectName: "intents.directory.copy." + entry.modelData.intent
                                    value: d.directoryLine(entry.modelData)
                                }
                            }
                        }
                    }
                }
            }

            // ── History ───────────────────────────────────────────────────
            LogosScrollView {
                id: historyScroll
                contentWidth: availableWidth
                clip: true

                ColumnLayout {
                    width: historyScroll.availableWidth
                    spacing: Theme.spacing.small

                    Hint {
                        objectName: "intents.history.hint"
                        visible: root.history.length === 0
                        text: qsTr("Nothing asked yet.")
                    }

                    RowLayout {
                        Layout.alignment: Qt.AlignRight
                        visible: root.history.length > 0
                        spacing: Theme.spacing.small

                        LogosButton {
                            id: copyAllButton
                            objectName: "intents.copyAll"
                            text: copyAll.recentlyCopied ? qsTr("Copied") : qsTr("Copy all")
                            onClicked: copyAll.copy()

                            // Writes the clipboard for "Copy all". Hidden, but
                            // laid over this button so its "Copied" bubble opens
                            // here rather than at the top of the page.
                            LogosCopyButton {
                                id: copyAll
                                objectName: "intents.copyAll.writer"
                                anchors.fill: parent
                                visible: false
                                value: root.historyText
                            }
                        }
                        LogosButton {
                            objectName: "intents.clearHistory"
                            text: qsTr("Clear")
                            onClicked: clearHistoryDialog.open()
                        }
                    }

                    Repeater {
                        model: root.history

                        delegate: LogosFrame {
                            id: event
                            required property var modelData
                            required property int index
                            objectName: "intents.history." + index
                            Layout.fillWidth: true

                            LogosItemLayout {
                                width: parent.width

                                LogosText {
                                    text: d.fill(qsTr("%1 asked for %2"), [event.modelData.requesterLabel, event.modelData.intent])
                                    font.pixelSize: Theme.typography.primaryText
                                    color: Theme.palette.text
                                    wrapMode: Text.Wrap
                                }
                                LogosText {
                                    Layout.topMargin: Theme.spacing.tiny
                                    text: d.outcome(event.modelData)
                                    font.pixelSize: Theme.typography.primaryText
                                    color: Theme.palette.textSecondary
                                    wrapMode: Text.Wrap
                                }
                                LogosText {
                                    text: d.moment(event.modelData.at)
                                    font.pixelSize: Theme.typography.secondaryText
                                    color: Theme.palette.textTertiary
                                }

                                trailing: CardCopy {
                                    objectName: "intents.history.copy." + event.index
                                    value: d.historyLine(event.modelData)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    LogosWarningDialog {
        id: revokeAllDialog
        objectName: "intents.revokeAllConfirm"

        preferredWidth: 420
        title: qsTr("Revoke all remembered choices?")

        body: LogosText {
            objectName: "intents.revokeAllConfirm.message"
            text: (root.rules.length === 1 ? qsTr("Every app will ask again which app answers. The one remembered choice " + "goes; the history stays.") : qsTr("Every app will ask again which app answers. All %1 remembered choices " + "go; the history stays.").arg(root.rules.length)) + (d.anyBlocked ? " " + qsTr("Apps you blocked may ask again.") : "")
            color: Theme.palette.textSecondary
            font.pixelSize: Theme.typography.secondaryText
            wrapMode: Text.WordWrap
        }

        leftActions: [
            LogosButton {
                objectName: "intents.revokeAllConfirm.cancel"
                text: qsTr("Cancel")
                onClicked: revokeAllDialog.close()
            }
        ]

        rightActions: [
            LogosButton {
                objectName: "intents.revokeAllConfirm.confirm"
                text: qsTr("Revoke all")
                variant: LogosButton.Variant.Primary
                onClicked: {
                    root.revokeAllRequested();
                    revokeAllDialog.close();
                }
            }
        ]
    }

    LogosWarningDialog {
        id: clearHistoryDialog
        objectName: "intents.clearHistoryConfirm"

        preferredWidth: 420
        title: qsTr("Clear the history?")

        body: LogosText {
            objectName: "intents.clearHistoryConfirm.message"
            text: d.requestCount === 1 ? qsTr("The one request in the history goes. Remembered choices stay.") : qsTr("All %1 requests in the history go. Remembered choices stay.").arg(d.requestCount)
            color: Theme.palette.textSecondary
            font.pixelSize: Theme.typography.secondaryText
            wrapMode: Text.WordWrap
        }

        leftActions: [
            LogosButton {
                objectName: "intents.clearHistoryConfirm.cancel"
                text: qsTr("Cancel")
                onClicked: clearHistoryDialog.close()
            }
        ]

        rightActions: [
            LogosButton {
                objectName: "intents.clearHistoryConfirm.confirm"
                text: qsTr("Clear")
                variant: LogosButton.Variant.Primary
                onClicked: {
                    root.clearHistoryRequested();
                    clearHistoryDialog.close();
                }
            }
        ]
    }
}
