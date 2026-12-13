import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons
import Basecamp.Installer

// Home's Welcome card: what Basecamp is and three first steps, in the words
// of https://logos.co/basecamp (no live numbers: they go stale). Each step's
// button says what it will really do (G8): Open an app that is installed,
// Install one the catalog has, nothing while the catalog is still being
// asked ("checking") and "Not available" for one it does not have (G2).
// Its x hides it (home's widget grid keeps that; Edit home shows it again).
// Narrow (`stacked`), the steps stack with full-width buttons.
//
// Data in: `steps` [{ id, title, text, appTitle, action: "open" | "install"
// | "checking" | "unavailable" }], `stacked`. Signals out: stepActivated(step), dismissed().
ColumnLayout {
    id: root

    property var steps: []
    property bool stacked: false

    signal stepActivated(var step)
    signal dismissed()

    function buttonText(step) {
        if (step.action === "open") return qsTr("Open %1").arg(step.appTitle)
        if (step.action === "install")
            return Stages.fill(qsTr("%1 %2"), Stages.actionWord(Types.RowAction.Install), step.appTitle)
        if (step.action === "checking") return step.appTitle
        return Stages.fill(qsTr("%1: %2"), step.appTitle, Stages.actionWord(Types.RowAction.NotAvailable))
    }

    spacing: Theme.spacing.small

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacing.small
        LogosText {
            Layout.fillWidth: true
            text: qsTr("Welcome to Basecamp")
            font.pixelSize: Theme.typography.subtitleText
            font.weight: Theme.typography.weightMedium
            wrapMode: Text.Wrap
        }
        LogosIconButton {
            objectName: "newTab.welcome.close"
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: Theme.size.touchTarget
            Layout.preferredHeight: Theme.size.touchTarget
            Layout.topMargin: -Theme.spacing.small
            Layout.rightMargin: -Theme.spacing.small
            iconSource: LogosIcons.close
            // Brightens on hover, as the tabs' ✕ does.
            iconColor: isActive ? Theme.palette.text : Theme.palette.textTertiary
            flat: true
            Accessible.name: qsTr("Hide Welcome")
            onClicked: root.dismissed()
        }
    }

    LogosText {
        Layout.fillWidth: true
        text: qsTr("Basecamp is a local-first launcher for peer-to-peer apps built on Logos. No cloud, no accounts: your keys, data and activity stay on your machine.")
        color: Theme.palette.textSecondary
        font.pixelSize: Theme.typography.primaryText
        wrapMode: Text.Wrap
    }

    LogosText {
        Layout.fillWidth: true
        Layout.topMargin: Theme.spacing.tiny
        text: qsTr("Start here:")
        font.pixelSize: Theme.typography.secondaryText
        font.weight: Theme.typography.weightMedium
        color: Theme.palette.textSecondary
    }

    GridLayout {
        Layout.fillWidth: true
        columns: root.stacked ? 1 : Math.max(1, root.steps.length)
        columnSpacing: Theme.spacing.large
        rowSpacing: Theme.spacing.medium

        Repeater {
            model: root.steps
            delegate: ColumnLayout {
                id: step
                required property var modelData
                objectName: "newTab.welcome.step." + modelData.id
                Layout.fillWidth: true
                // Equal columns: a layout weight, not a size.
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                spacing: Theme.spacing.tiny
                LogosText {
                    Layout.fillWidth: true
                    text: step.modelData.title
                    font.pixelSize: Theme.typography.primaryText
                    font.weight: Theme.typography.weightMedium
                    wrapMode: Text.Wrap
                }
                LogosText {
                    Layout.fillWidth: true
                    text: step.modelData.text
                    color: Theme.palette.textSecondary
                    font.pixelSize: Theme.typography.secondaryText
                    wrapMode: Text.Wrap
                }
                LogosButton {
                    objectName: "newTab.welcome.button." + step.modelData.id
                    Layout.topMargin: Theme.spacing.tiny
                    Layout.fillWidth: root.stacked
                    enabled: step.modelData.action === "open" || step.modelData.action === "install"
                    text: root.buttonText(step.modelData)
                    onClicked: root.stepActivated(step.modelData)
                }
            }
        }
    }

    // The card is as tall as home's grid makes it: the note sits at its foot.
    Item { Layout.fillHeight: true }

    LogosText {
        Layout.fillWidth: true
        Layout.topMargin: Theme.spacing.tiny
        text: qsTr("Experimental software on testnet. Apps may change without notice.")
        color: Theme.palette.textTertiary
        font.pixelSize: Theme.typography.secondaryText
        wrapMode: Text.Wrap
    }
}
