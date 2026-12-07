import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Logos.Controls
import Logos.Layouts
import Logos.Theme

// Settings > Intents (#612): what the chooser was told to remember, which
// installed app provides or uses which intent, and what was asked lately.
// The shell's alone; no app sees any of it.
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
    signal clearHistoryRequested()

    QtObject {
        id: d

        // One pass, unlike chained arg(): a name that reads "%2" stays as it is.
        function fill(template, values) {
            return template.replace(/%([1-9])/g, (match, n) => n <= values.length ? values[n - 1] : match)
        }

        function day(date) {
            const when = new Date(date)
            return isNaN(when.getTime()) ? "" : when.toLocaleDateString(Qt.locale(), "d MMM yyyy")
        }

        function moment(date) {
            const when = new Date(date)
            return isNaN(when.getTime()) ? "" : when.toLocaleString(Qt.locale(), "d MMM, HH:mm")
        }

        function outcome(entry) {
            switch (entry.outcome) {
            case "chosen":     return qsTr("%1, chosen").arg(entry.providerLabel)
            case "remembered": return qsTr("%1, by a remembered choice").arg(entry.providerLabel)
            case "cancelled":  return qsTr("Cancelled")
            case "ended":      return qsTr("Ended before a choice")
            default:           return entry.outcome
            }
        }
    }

    component SectionTitle: LogosText {
        Layout.fillWidth: true
        font.pixelSize: Theme.typography.subtitleText
        font.weight: Theme.typography.weightBold
        color: Theme.palette.text
        wrapMode: Text.Wrap
    }

    component Hint: LogosText {
        Layout.fillWidth: true
        font.pixelSize: Theme.typography.secondaryText
        color: Theme.palette.textTertiary
        wrapMode: Text.Wrap
    }

    LogosScrollView {
        id: scroll
        anchors.fill: parent
        anchors.margins: Theme.pageMargin(root.width)
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroll.availableWidth
            spacing: Theme.spacing.xlarge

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
                    text: qsTr("When an app asks for something another app does, Basecamp asks you "
                               + "which app answers. Here is what you told it to remember, and what "
                               + "was asked.")
                }
            }

            // ── Remembered choices ────────────────────────────────────────
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.small

                SectionTitle { text: qsTr("Remembered choices") }
                Hint {
                    objectName: "intents.rules.empty"
                    visible: root.rules.length === 0
                    text: qsTr("Nothing remembered. To skip the question next time, pick "
                               + "“Always…” when Basecamp asks which app to use.")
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
                                text: d.fill(qsTr("%1 → %2"), [rule.modelData.requesterLabel,
                                                                 rule.modelData.providerLabel])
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
                                objectName: "intents.revoke." + rule.modelData.intent + "."
                                            + rule.modelData.requester
                                text: qsTr("Revoke")
                                onClicked: root.revokeRequested(rule.modelData.intent,
                                                                rule.modelData.requester)
                            }
                        }
                    }
                }
            }

            // ── Directory ─────────────────────────────────────────────────
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.small

                SectionTitle { text: qsTr("Directory") }
                Hint {
                    text: root.directory.length === 0
                          ? qsTr("No installed app provides or uses an intent.")
                          : qsTr("Every intent your installed apps provide or use.")
                }

                Repeater {
                    model: root.directory

                    delegate: ColumnLayout {
                        id: entry
                        required property var modelData
                        objectName: "intents.directory." + modelData.intent
                        Layout.fillWidth: true
                        spacing: 0

                        LogosText {
                            Layout.fillWidth: true
                            text: entry.modelData.intent
                            font.family: Theme.typography.mono
                            font.pixelSize: Theme.typography.primaryText
                            color: Theme.palette.text
                            wrapMode: Text.WrapAnywhere
                        }
                        LogosText {
                            Layout.fillWidth: true
                            text: entry.modelData.providers.length > 0
                                  ? qsTr("Provided by %1").arg(entry.modelData.providers.join(", "))
                                  : qsTr("Nothing installed provides it")
                            font.pixelSize: Theme.typography.secondaryText
                            color: Theme.palette.textSecondary
                            wrapMode: Text.Wrap
                        }
                        LogosText {
                            Layout.fillWidth: true
                            visible: entry.modelData.users.length > 0
                            text: qsTr("Used by %1").arg(entry.modelData.users.join(", "))
                            font.pixelSize: Theme.typography.secondaryText
                            color: Theme.palette.textTertiary
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            // ── History ───────────────────────────────────────────────────
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.small

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing.small

                    SectionTitle { text: qsTr("History") }
                    LogosButton {
                        objectName: "intents.clearHistory"
                        visible: root.history.length > 0
                        text: qsTr("Clear")
                        onClicked: root.clearHistoryRequested()
                    }
                }
                Hint {
                    text: root.history.length === 0
                          ? qsTr("Nothing asked yet.")
                          : qsTr("Kept on this device only, the last 200 requests at most.")
                }

                Repeater {
                    model: root.history

                    delegate: ColumnLayout {
                        id: event
                        required property var modelData
                        required property int index
                        objectName: "intents.history." + index
                        Layout.fillWidth: true
                        spacing: 0

                        LogosText {
                            Layout.fillWidth: true
                            text: d.fill(qsTr("%1 asked for %2"), [event.modelData.requesterLabel,
                                                                       event.modelData.intent])
                            font.pixelSize: Theme.typography.primaryText
                            color: Theme.palette.text
                            wrapMode: Text.Wrap
                        }
                        LogosText {
                            Layout.fillWidth: true
                            text: d.moment(event.modelData.at) + " · " + d.outcome(event.modelData)
                            font.pixelSize: Theme.typography.secondaryText
                            color: Theme.palette.textTertiary
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }
}
