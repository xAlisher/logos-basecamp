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

    // [{ intent, requester, requesterLabel, provider, providerLabel, createdAt }]
    property var rules: []
    // [{ intent, providers: [label], users: [label] }]
    property var directory: []
    // [{ at, intent, requesterLabel, providerLabel, outcome }], newest first
    property var history: []

    signal revokeRequested(string intent, string requester)
    signal revokeAllRequested
    signal clearHistoryRequested

    // The text "Copy all" puts on the clipboard: one line per request.
    readonly property string historyText: root.history.map(entry => d.historyLine(entry)).join("\n")

    QtObject {
        id: d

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
            case "cancelled":
                return qsTr("Cancelled");
            case "ended":
                return qsTr("Ended before a choice");
            default:
                return entry.outcome;
            }
        }

        function providedBy(entry) {
            return entry.providers.length > 0 ? qsTr("Provided by %1").arg(entry.providers.join(", ")) : qsTr("Nothing installed provides it");
        }

        function usedBy(entry) {
            return entry.users.length > 0 ? qsTr("Used by %1").arg(entry.users.join(", ")) : "";
        }

        // What a card's copy button puts on the clipboard: the card as one line.
        function directoryLine(entry) {
            return [entry.intent, d.providedBy(entry), d.usedBy(entry)].filter(part => part !== "").join(" · ");
        }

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
                text: qsTr("When an app asks for something another app does, Basecamp asks you " + "which app answers. Here is what you told it to remember, and what " + "was asked.")
            }
        }

        LogosTabBar {
            id: tabs
            objectName: "intents.tabs"
            Layout.fillWidth: true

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
                    width: rulesScroll.availableWidth
                    spacing: Theme.spacing.small

                    Hint {
                        objectName: "intents.rules.empty"
                        text: root.rules.length === 0 ? qsTr("Nothing remembered. To skip the question next time, pick " + "“Always…” when Basecamp asks which app to use.") : qsTr("Requests that skip the question. Revoke one and Basecamp " + "asks again.")
                    }
                    LogosButton {
                        objectName: "intents.revokeAll"
                        Layout.alignment: Qt.AlignRight
                        text: qsTr("Revoke all")
                        enabled: root.rules.length > 0
                        onClicked: revokeAllDialog.open()
                    }

                    Repeater {
                        model: root.rules

                        delegate: LogosFrame {
                            id: rule
                            required property var modelData
                            objectName: "intents.rule." + modelData.intent + "." + modelData.requester
                            Layout.fillWidth: true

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
                                    text: d.fill(qsTr("%1 → %2"), [rule.modelData.requesterLabel, rule.modelData.providerLabel])
                                    font.pixelSize: Theme.typography.primaryText
                                    color: Theme.palette.textSecondary
                                    wrapMode: Text.Wrap
                                }
                                LogosText {
                                    text: qsTr("since %1").arg(d.day(rule.modelData.createdAt))
                                    font.pixelSize: Theme.typography.secondaryText
                                    color: Theme.palette.textTertiary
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

                    Hint {
                        objectName: "intents.directory.hint"
                        text: root.directory.length === 0 ? qsTr("No installed app provides or uses an intent.") : qsTr("Every intent your installed apps provide or use.")
                    }

                    Repeater {
                        model: root.directory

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
                                LogosText {
                                    Layout.topMargin: Theme.spacing.tiny
                                    text: d.providedBy(entry.modelData)
                                    font.pixelSize: Theme.typography.primaryText
                                    color: Theme.palette.textSecondary
                                    wrapMode: Text.Wrap
                                }
                                LogosText {
                                    visible: text !== ""
                                    text: d.usedBy(entry.modelData)
                                    font.pixelSize: Theme.typography.secondaryText
                                    color: Theme.palette.textTertiary
                                    wrapMode: Text.Wrap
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
                        text: root.history.length === 0 ? qsTr("Nothing asked yet.") : qsTr("Kept on this device only, the last 200 requests at most.")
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
                        }
                        LogosButton {
                            objectName: "intents.clearHistory"
                            text: qsTr("Clear")
                            onClicked: root.clearHistoryRequested()
                        }

                        // Writes the clipboard for "Copy all"; the button above
                        // shows the feedback, so this one stays out of sight.
                        LogosCopyButton {
                            id: copyAll
                            objectName: "intents.copyAll.writer"
                            visible: false
                            value: root.historyText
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
            text: root.rules.length === 1 ? qsTr("Every app will ask again which app answers. The one remembered choice " + "goes; the history stays.") : qsTr("Every app will ask again which app answers. All %1 remembered choices " + "go; the history stays.").arg(root.rules.length)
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
}
