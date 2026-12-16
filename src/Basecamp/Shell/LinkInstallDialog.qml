pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Logos.Controls
import Logos.Theme
import Basecamp.Installer

// "Add this repository and install these apps?", for a `basecamp://` link
// (docs/experiments/DEEPLINK-INSTALL.md).
//
// Built like IntentChooserDialog, which it sits beside: the same chrome
// (IntentDialog), the same card rows, the same "From" address row. The rows add
// a checkbox, since here the person picks several.
//
// DATA IN, SIGNALS OUT. `linkState` is the backend's (LinkInstallFlow::state());
// the dialog opens while its phase is anything but "idle" and closes when it
// goes back. It decides nothing: the button sends the checked names, and the
// backend checks them again against what it offered.
//
// EVERY STRING HERE IS EITHER BASECAMP'S OR LABELLED AS THE REPOSITORY'S. A
// link has no identity Basecamp can vouch for, so the first line says so; the
// repository's own name and its apps' display names are shown beside their
// address and package names, never instead of them.
IntentDialog {
    id: root

    objectName: "linkInstallDialog"

    // ── Data in ────────────────────────────────────────────────────────────
    property var linkState: ({ phase: "idle" })

    // ── Signals out ────────────────────────────────────────────────────────
    signal confirmed(var names)
    signal cancelled()
    signal retryRequested()

    readonly property string phase: (linkState && linkState.phase) || "idle"
    // For tests: the names the button would send.
    readonly property var checkedNames: d.checkedNames

    onPhaseChanged: {
        if (root.phase === "idle") {
            d.answered = true
            root.close()
            return
        }
        if (root.phase === "ready")
            d.resetChecks()
        if (!root.visible) {
            d.answered = false
            root.open()
        }
    }

    // Escape, or any dismissal the dialog didn't make: the person said no.
    onClosed: {
        if (!d.answered)
            root.cancelled()
        d.answered = false
    }

    title: root.phase === "loading" ? qsTr("Opening a link")
         : root.phase === "unreachable" ? qsTr("Couldn't reach the repository")
         : root.phase === "invalid" ? qsTr("Not a repository")
         : d.single ? qsTr("Install %1?").arg(d.firstName)
         : qsTr("Install apps?")

    QtObject {
        id: d

        readonly property var repository: (root.linkState && root.linkState.repository) || ({})
        readonly property var apps: (root.linkState && root.linkState.apps) || []
        readonly property bool single: !!(root.linkState && root.linkState.single)
        readonly property string firstName: d.apps.length > 0 ? (d.apps[0].displayName || d.apps[0].name) : ""
        readonly property bool added: !!d.repository.added
        readonly property bool enabled: !!d.repository.enabled
        readonly property int maxApps: 20
        // As IntentChooserDialog: one row height, one icon size.
        readonly property int rowHeight: 56
        readonly property int iconSize: 32

        // name -> checked, seeded from the backend's `checked` at each ready.
        property var checks: ({})
        property bool answered: false

        readonly property var checkedNames: {
            const out = []
            for (let i = 0; i < d.apps.length; ++i) {
                const a = d.apps[i]
                if (a.status === "available" && d.checks[a.name] === true)
                    out.push(a.name)
            }
            return out
        }
        readonly property int count: d.checkedNames.length

        function resetChecks() {
            const c = {}
            for (let i = 0; i < d.apps.length; ++i)
                c[d.apps[i].name] = d.apps[i].checked === true
            d.checks = c
        }

        function toggle(name) {
            const c = Object.assign({}, d.checks)
            c[name] = !c[name]
            d.checks = c
        }

        readonly property string primaryText: {
            if (d.count === 0)
                return d.added ? (d.enabled ? qsTr("Install") : qsTr("Turn on repository"))
                               : qsTr("Add repository")
            if (d.count === 1)
                return d.added ? qsTr("Install") : qsTr("Add and install")
            return d.added ? qsTr("Install %1 apps").arg(d.count)
                           : qsTr("Add and install %1 apps").arg(d.count)
        }
        readonly property bool canConfirm: root.phase === "ready" && d.count <= d.maxApps
                                           && (d.count > 0 || !d.added || !d.enabled)

        readonly property string stateLine: !d.added
            ? qsTr("New repository. It will be added to your repositories.")
            : d.enabled ? qsTr("Already in your repositories.")
                        : qsTr("In your repositories but turned off. It will be turned on.")

        readonly property string trustLine: d.repository.unsigned
            ? qsTr("Unsigned. Nobody vouches for these apps.")
            : qsTr("Says it is signed by %1. Basecamp checks each signature before it installs.")
                  .arg((d.repository.signers || []).join(", "))

        // " <reason>." from a reason that may or may not end in a stop.
        function sentence(text) {
            const t = (text || "").trim()
            if (t === "")
                return ""
            return " " + t.charAt(0).toUpperCase() + t.slice(1) + (/[.!?]$/.test(t) ? "" : ".")
        }

        function statusText(status) {
            switch (status) {
            case "installed": return qsTr("Installed")
            case "no_build":  return qsTr("No build for this system")
            case "not_found": return qsTr("Not in this repository")
            case "not_app":   return qsTr("Not an app")
            default:          return ""
            }
        }

        // The backend going back to "idle" closes the dialog as answered; a
        // refused confirm leaves it up, still able to cancel.
        function answer() {
            root.confirmed(d.checkedNames)
        }
    }

    rightActions: [
        LogosButton {
            objectName: "linkInstallCancel"
            text: root.phase === "invalid" ? qsTr("Close") : qsTr("Cancel")
            onClicked: root.close()
        },
        LogosButton {
            objectName: "linkInstallRetry"
            text: qsTr("Try again")
            visible: root.phase === "unreachable"
            onClicked: root.retryRequested()
        },
        LogosButton {
            objectName: "linkInstallConfirm"
            text: d.primaryText
            variant: LogosButton.Variant.Primary
            visible: root.phase === "ready"
            enabled: d.canConfirm
            onClicked: d.answer()
        }
    ]

    contentItem: ColumnLayout {
        spacing: Theme.spacing.medium

        // Where it came from (G1): all there is to say about a link's author.
        LogosText {
            objectName: "linkInstallProvenance"
            Layout.fillWidth: true
            text: qsTr("Opened from a link. Basecamp can't tell who made it.")
            font.pixelSize: Theme.typography.secondaryText
            color: Theme.palette.textSecondary
            wrapMode: Text.Wrap
        }

        // ── The repository ─────────────────────────────────────────────────
        Item {
            objectName: "linkInstallRepository"
            Layout.fillWidth: true
            implicitHeight: repoColumn.implicitHeight + 2 * Theme.spacing.medium

            LogosFrame {
                anchors.fill: parent
                padding: 0
            }

            ColumnLayout {
                id: repoColumn
                anchors.fill: parent
                anchors.margins: Theme.spacing.medium
                spacing: Theme.spacing.tiny

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing.small
                    visible: root.phase === "ready"

                    LogosTile {
                        Layout.preferredWidth: implicitWidth
                        Layout.preferredHeight: implicitHeight
                        Layout.alignment: Qt.AlignVCenter
                        label: d.repository.displayName || ""
                        tileSize: d.iconSize
                        interactive: false
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0

                        LogosText {
                            objectName: "linkInstallRepositoryName"
                            Layout.fillWidth: true
                            text: d.repository.displayName || ""
                            font.pixelSize: Theme.typography.primaryText
                            color: Theme.palette.text
                            elide: Text.ElideRight
                        }
                        LogosText {
                            objectName: "linkInstallRepositoryState"
                            Layout.fillWidth: true
                            text: d.stateLine
                            font.pixelSize: Theme.typography.secondaryText
                            color: Theme.palette.textSecondary
                            wrapMode: Text.Wrap
                        }
                    }
                }

                // Its address, as the chooser's details show where an app is
                // from: the one thing here a person can check elsewhere.
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing.small

                    // As wide as the tile above, so the address lines up with the name.
                    LogosText {
                        Layout.preferredWidth: Math.max(d.iconSize, implicitWidth)
                        Layout.alignment: Qt.AlignTop
                        text: qsTr("From")
                        font.pixelSize: Theme.typography.secondaryText
                        color: Theme.palette.textSubtle
                    }
                    LogosSelectableText {
                        objectName: "linkInstallRepositoryUrl"
                        Layout.fillWidth: true
                        text: d.repository.url || ""
                        font.pixelSize: Theme.typography.secondaryText
                        color: Theme.palette.textSecondary
                        wrapMode: TextEdit.WrapAnywhere
                        persistentSelection: true
                    }
                    LogosCopyButton {
                        Layout.alignment: Qt.AlignTop
                        value: d.repository.url || ""
                        size: 20
                        iconSize: 14
                    }
                }

                LogosText {
                    objectName: "linkInstallTrust"
                    Layout.fillWidth: true
                    visible: root.phase === "ready"
                    text: d.trustLine
                    font.pixelSize: Theme.typography.secondaryText
                    color: Theme.palette.textSecondary
                    wrapMode: Text.Wrap
                }
            }
        }

        LogosNotice {
            objectName: "linkInstallSameName"
            Layout.fillWidth: true
            visible: root.phase === "ready" && (d.repository.sameNameAs || "") !== ""
            severity: LogosNotice.Warning
            message: qsTr("Another repository you added is also called %1.").arg(d.repository.sameNameAs || "")
        }

        // ── Loading, or why not ────────────────────────────────────────────
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacing.small
            visible: root.phase === "loading"

            LogosSpinner {
                objectName: "linkInstallSpinner"
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
                running: root.phase === "loading"
            }
            LogosText {
                Layout.fillWidth: true
                text: qsTr("Reading the repository…")
                font.pixelSize: Theme.typography.primaryText
                color: Theme.palette.textSecondary
            }
        }

        LogosText {
            objectName: "linkInstallProblem"
            Layout.fillWidth: true
            visible: root.phase === "unreachable" || root.phase === "invalid"
            text: (root.phase === "unreachable"
                       ? qsTr("Basecamp couldn't reach this repository.")
                       : qsTr("This address isn't a Basecamp repository."))
                  + d.sentence(root.linkState ? root.linkState.message : "")
                  + " " + qsTr("Nothing was added or installed.")
            font.pixelSize: Theme.typography.primaryText
            color: Theme.palette.text
            wrapMode: Text.Wrap
        }

        // ── The apps ───────────────────────────────────────────────────────
        LogosListView {
            objectName: "linkInstallApps"
            Layout.fillWidth: true
            // Four and a half rows: a cut row says the list goes on.
            Layout.preferredHeight: Math.min(contentHeight, 4.5 * d.rowHeight + 4 * Theme.spacing.small)
            visible: root.phase === "ready"
            model: d.apps
            interactive: contentHeight > height
            spacing: Theme.spacing.small

            delegate: Item {
                id: card

                required property var modelData
                readonly property bool canCheck: card.modelData.status === "available"

                width: ListView.view.width
                implicitHeight: row.implicitHeight

                LogosFrame {
                    anchors.fill: parent
                    padding: 0
                }

                LogosItemDelegate {
                    id: row

                    objectName: "linkInstallApp_" + card.modelData.name
                    anchors.fill: parent
                    implicitHeight: d.rowHeight
                    radius: Theme.spacing.radiusSmall
                    highlighted: card.canCheck && d.checks[card.modelData.name] === true
                    onClicked: if (card.canCheck) d.toggle(card.modelData.name)

                    contentItem: RowLayout {
                        spacing: Theme.spacing.small

                        LogosTile {
                            Layout.preferredWidth: implicitWidth
                            Layout.preferredHeight: implicitHeight
                            Layout.alignment: Qt.AlignVCenter
                            label: card.modelData.displayName || card.modelData.name
                            tileSize: d.iconSize
                            interactive: false
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 0

                            LogosText {
                                Layout.fillWidth: true
                                text: card.modelData.displayName || card.modelData.name
                                font.pixelSize: Theme.typography.primaryText
                                color: card.canCheck ? Theme.palette.text : Theme.palette.textSecondary
                                elide: Text.ElideRight
                            }
                            // The package name always: a display name is
                            // whatever its author typed.
                            LogosText {
                                objectName: "linkInstallAppSubtitle_" + card.modelData.name
                                Layout.fillWidth: true
                                text: [card.modelData.name,
                                       card.modelData.version || "",
                                       card.modelData.size > 0 ? Downloads.bytes(card.modelData.size) : ""]
                                      .filter(function (s) { return s !== "" }).join(" · ")
                                font.pixelSize: Theme.typography.secondaryText
                                color: Theme.palette.textSubtle
                                elide: Text.ElideRight
                            }
                        }

                        LogosText {
                            objectName: "linkInstallAppStatus_" + card.modelData.name
                            Layout.alignment: Qt.AlignVCenter
                            visible: !card.canCheck
                            text: d.statusText(card.modelData.status)
                            font.pixelSize: Theme.typography.secondaryText
                            color: Theme.palette.textSubtle
                        }

                        LogosCheckbox {
                            objectName: "linkInstallAppCheck_" + card.modelData.name
                            Layout.alignment: Qt.AlignVCenter
                            visible: card.canCheck
                            Accessible.name: card.modelData.displayName || card.modelData.name
                            checked: d.checks[card.modelData.name] === true
                            onClicked: d.toggle(card.modelData.name)
                        }
                    }
                }
            }
        }

        LogosText {
            objectName: "linkInstallTooMany"
            Layout.fillWidth: true
            visible: root.phase === "ready" && d.count > d.maxApps
            text: qsTr("Up to %1 apps at a time.").arg(d.maxApps)
            font.pixelSize: Theme.typography.secondaryText
            color: Theme.palette.textSecondary
        }
    }
}
