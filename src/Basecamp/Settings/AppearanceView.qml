pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs

import Logos.Controls
import Logos.Theme

// Settings → Appearance. Pick a theme, add your own theme.json, or remove one
// you added
Item {
    id: root

    signal installRequested(url file)
    signal selectRequested(string themeId)
    signal removeRequested(string themeId)
    signal shellSelectRequested(string shellId)

    // Settings > Appearance > Shell. "basecampium" (shown as "Basecamp") or
    // "legacy". `chosenShell` is what Basecamp starts with next time,
    // `runningShell` what is running now.
    property string chosenShell: "basecampium"
    property string runningShell: "basecampium"

    // The home role (docs/experiments/APP-ROLES.md): "" = Basecamp home, else
    // the app a New tab opens. `homeCandidates`: [{name, displayName, iconPath}]
    // of the installed apps that provide home.show.
    property string homeApp: ""
    property var homeCandidates: []
    signal homeSelectRequested(string app)

    // The Basecamp shell's layout: "tabs" (default) or "desktop". Like the
    // shell, `chosenLayout` applies the next time Basecamp opens;
    // `runningLayout` is the one on screen ("" in Basecamp Legacy).
    property string chosenLayout: "tabs"
    property string runningLayout: "tabs"
    signal layoutSelectRequested(string layout)

    // The desktop layout's wallpaper: "basecamp" (the photo) or "plain", and
    // how the photo fits: "fit", "fill" or "stretch". Applies at once.
    property string wallpaper: "basecamp"
    property string wallpaperFit: "fit"
    signal wallpaperSelectRequested(string id)
    signal wallpaperFitSelectRequested(string fit)

    // A radio with a title and an optional line under it; the title is a tap target too.
    component ChoiceRow: RowLayout {
        id: choice
        property string choiceName
        property string title
        property string detail
        property bool selected: false
        signal chosen()

        Layout.fillWidth: true
        spacing: Theme.spacing.small

        LogosRadioButton {
            objectName: choice.choiceName
            Layout.alignment: Qt.AlignTop
            Accessible.name: choice.title
            checked: choice.selected
            onClicked: choice.chosen()
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            LogosText {
                Layout.fillWidth: true
                text: choice.title
                font.pixelSize: Theme.typography.primaryText
                color: Theme.palette.text
                wrapMode: Text.Wrap
                TapHandler { onTapped: choice.chosen() }
            }
            LogosText {
                Layout.fillWidth: true
                visible: choice.detail.length > 0
                text: choice.detail
                font.pixelSize: Theme.typography.secondaryText
                color: Theme.palette.textSecondary
                wrapMode: Text.Wrap
            }
        }
    }

    // `result` is Logos::ThemeManager::install()'s
    // { ok, id, name, errors, warnings }. A clean install is a toast; problems
    // stay on the page until dismissed, so they can be read.
    function showInstallResult(result) {
        if (result.ok && result.warnings.length === 0) {
            d.showToast(qsTr("Added “%1”").arg(result.name), qsTr("It's now your theme."))
        } else if (result.ok) {
            d.showNotice(LogosNotice.Warning,
                         qsTr("Added “%1”, but some of it was ignored").arg(result.name),
                         result.warnings.join("\n"))
        } else {
            d.showNotice(LogosNotice.Error, qsTr("That file isn't a valid theme"),
                         result.errors.join("\n"))
        }
    }

    // `result` is Logos::ThemeManager::remove()'s { ok, id, name, errors }.
    function showRemoveResult(result) {
        if (result.ok)
            d.showToast(qsTr("Removed “%1”").arg(result.name),
                        d.removedWasCurrent ? qsTr("Switched back to Dark.")
                                            : qsTr("It's no longer in your themes."))
        else
            d.showNotice(LogosNotice.Error, qsTr("Couldn't remove the theme"),
                         result.errors.join("\n"))
    }

    QtObject {
        id: d

        // Theme.themeInfo entries in Theme.themeNames order: Dark first.
        readonly property var themes: Theme.themeNames.map(id => Theme.themeInfo[id])

        // A theme's own colour for `token`, Dark's where the theme leaves it out.
        // Read per row for the swatch, so any theme, not only the current one.
        function themeColour(id, token) {
            return ThemeRegistry.paletteOf(id)[token]
        }

        // The theme the remove dialog asks about.
        property var pendingRemove: null
        property bool removedWasCurrent: false

        property int resultSeverity: LogosNotice.Info
        property string resultTitle: ""
        property string resultMessage: ""

        function showNotice(severity, title, message) {
            resultSeverity = severity
            resultTitle = title
            resultMessage = message
        }

        function showToast(title, message) {
            resultTitle = ""
            toast.show(title, message)
        }
    }

    FileDialog {
        id: fileDialog
        objectName: "appearance.fileDialog"
        title: qsTr("Choose a theme file")
        modality: Qt.NonModal
        nameFilters: [qsTr("Logos theme (*.json)")]
        onAccepted: root.installRequested(selectedFile)
    }

    LogosScrollView {
        id: scroll
        anchors.fill: parent
        anchors.margins: Theme.spacing.large
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroll.availableWidth
            spacing: Theme.spacing.large

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.tiny

                LogosText {
                    Layout.fillWidth: true
                    text: qsTr("Appearance")
                    font.pixelSize: Theme.typography.panelTitleText
                    font.weight: Theme.typography.weightMedium
                    color: Theme.palette.text
                    wrapMode: Text.Wrap
                }
                LogosText {
                    text: qsTr("Choose a theme, or add your own theme file.")
                    font.pixelSize: Theme.typography.secondaryText
                    color: Theme.palette.textSecondary
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }

            // One row per theme: pick with the radio, remove the ones you added.
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.tiny

                Repeater {
                    model: d.themes
                    delegate: ThemeListDelegate {
                        id: themeRow
                        required property var modelData
                        Layout.fillWidth: true
                        themeId: themeRow.modelData.id
                        name: themeRow.modelData.name
                        author: themeRow.modelData.author
                        builtin: themeRow.modelData.builtin
                        current: themeRow.modelData.id === Theme.currentTheme
                        background: d.themeColour(themeRow.modelData.id, "background")
                        accent: d.themeColour(themeRow.modelData.id, "primary")
                        onSelectRequested: root.selectRequested(themeRow.themeId)
                        onRemoveRequested: {
                            d.pendingRemove = themeRow.modelData
                            removeDialog.open()
                        }
                    }
                }
            }

            LogosButton {
                objectName: "appearance.addButton"
                text: qsTr("Add custom theme…")
                variant: LogosButton.Variant.Primary
                onClicked: fileDialog.open()
            }

            // Errors and warnings quote keys from the file: keep them plain text.
            LogosNotice {
                objectName: "appearance.resultNotice"
                Layout.fillWidth: true
                shown: d.resultTitle.length > 0
                closable: true
                severity: d.resultSeverity
                title: d.resultTitle
                message: d.resultMessage
                titleItem.textFormat: Text.PlainText
                messageItem.textFormat: Text.PlainText
                onDismissed: d.resultTitle = ""
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.size.borderWidth
                color: Theme.palette.borderSubtle
            }

            // Shell: Basecamp (tabs) or Basecamp Legacy (sidebar).
            ColumnLayout {
                objectName: "appearance.shell"
                Layout.fillWidth: true
                spacing: Theme.spacing.tiny

                LogosText {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("Shell")
                    font.pixelSize: Theme.typography.subtitleText
                    font.weight: Theme.typography.weightMedium
                    color: Theme.palette.text
                }

                Repeater {
                    model: [
                        { id: "basecampium", title: qsTr("Basecamp"),
                          text: qsTr("Apps open as tabs, with a home page for search and recent apps.") },
                        { id: "legacy", title: qsTr("Basecamp Legacy"),
                          text: qsTr("The earlier layout: apps in a sidebar.") }
                    ]

                    delegate: RowLayout {
                        id: shellRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.spacing.small

                        LogosRadioButton {
                            objectName: "appearance.shell." + shellRow.modelData.id
                            Layout.alignment: Qt.AlignTop
                            Accessible.name: shellRow.modelData.title
                            checked: root.chosenShell === shellRow.modelData.id
                            onClicked: root.shellSelectRequested(shellRow.modelData.id)
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            LogosText {
                                Layout.fillWidth: true
                                text: shellRow.modelData.title
                                font.pixelSize: Theme.typography.primaryText
                                color: Theme.palette.text
                                wrapMode: Text.Wrap
                                TapHandler { onTapped: root.shellSelectRequested(shellRow.modelData.id) }
                            }
                            LogosText {
                                Layout.fillWidth: true
                                text: shellRow.modelData.text
                                font.pixelSize: Theme.typography.secondaryText
                                color: Theme.palette.textSecondary
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }

                LogosText {
                    objectName: "appearance.shell.next"
                    Layout.fillWidth: true
                    visible: root.chosenShell !== root.runningShell
                    text: qsTr("Basecamp switches the next time you open it.")
                    font.pixelSize: Theme.typography.secondaryText
                    color: Theme.palette.textSecondary
                    wrapMode: Text.Wrap
                }
            }

            // Layout of the Basecamp shell (not Legacy): tabs, or a desktop.
            ColumnLayout {
                objectName: "appearance.layout"
                Layout.fillWidth: true
                visible: root.runningShell === "basecampium"
                spacing: Theme.spacing.tiny

                LogosText {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("Layout")
                    font.pixelSize: Theme.typography.subtitleText
                    font.weight: Theme.typography.weightMedium
                    color: Theme.palette.text
                }

                ChoiceRow {
                    choiceName: "appearance.layout.tabs"
                    title: qsTr("Tabs")
                    detail: qsTr("Apps open as tabs in one window.")
                    selected: root.chosenLayout === "tabs"
                    onChosen: root.layoutSelectRequested("tabs")
                }
                ChoiceRow {
                    choiceName: "appearance.layout.desktop"
                    title: qsTr("Desktop")
                    detail: qsTr("Full screen, with a wallpaper and a dock; every app opens in its own window.")
                    selected: root.chosenLayout === "desktop"
                    onChosen: root.layoutSelectRequested("desktop")
                }

                LogosText {
                    objectName: "appearance.layout.next"
                    Layout.fillWidth: true
                    visible: root.chosenLayout !== root.runningLayout
                    text: qsTr("Basecamp switches the next time you open it.")
                    font.pixelSize: Theme.typography.secondaryText
                    color: Theme.palette.textSecondary
                    wrapMode: Text.Wrap
                }
            }

            // Wallpaper: only where there is one, the desktop layout.
            ColumnLayout {
                objectName: "appearance.wallpaper"
                Layout.fillWidth: true
                visible: root.runningShell === "basecampium" && root.runningLayout === "desktop"
                spacing: Theme.spacing.tiny

                LogosText {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("Wallpaper")
                    font.pixelSize: Theme.typography.subtitleText
                    font.weight: Theme.typography.weightMedium
                    color: Theme.palette.text
                }

                ChoiceRow {
                    choiceName: "appearance.wallpaper.basecamp"
                    title: qsTr("Glowing Tents")
                    detail: qsTr("Basecamp's photo.")
                    selected: root.wallpaper === "basecamp"
                    onChosen: root.wallpaperSelectRequested("basecamp")
                }
                ChoiceRow {
                    choiceName: "appearance.wallpaper.plain"
                    title: qsTr("Plain")
                    detail: qsTr("The theme's background colour.")
                    selected: root.wallpaper === "plain"
                    onChosen: root.wallpaperSelectRequested("plain")
                }

                LogosText {
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.spacing.small
                    visible: root.wallpaper === "basecamp"
                    wrapMode: Text.Wrap
                    text: qsTr("Photo size")
                    font.pixelSize: Theme.typography.primaryText
                    font.weight: Theme.typography.weightMedium
                    color: Theme.palette.text
                }
                Repeater {
                    model: root.wallpaper === "basecamp" ? [
                        { id: "fit",     title: qsTr("Fit"),     text: qsTr("The whole photo; the room around it is blurred.") },
                        { id: "fill",    title: qsTr("Fill"),    text: qsTr("Covers the screen; the edges may be cut.") },
                        { id: "stretch", title: qsTr("Stretch"), text: qsTr("Covers the screen, out of proportion.") }
                    ] : []
                    delegate: ChoiceRow {
                        required property var modelData
                        choiceName: "appearance.wallpaperFit." + modelData.id
                        title: modelData.title
                        detail: modelData.text
                        selected: root.wallpaperFit === modelData.id
                        onChosen: root.wallpaperFitSelectRequested(modelData.id)
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.size.borderWidth
                color: Theme.palette.borderSubtle
            }

            // Home: what a New tab opens (Basecamp only, not Legacy).
            ColumnLayout {
                objectName: "appearance.home"
                Layout.fillWidth: true
                visible: root.runningShell === "basecampium"
                spacing: Theme.spacing.tiny

                LogosText {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("Home")
                    font.pixelSize: Theme.typography.subtitleText
                    font.weight: Theme.typography.weightMedium
                    color: Theme.palette.text
                }
                LogosText {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: root.homeCandidates.length === 0
                          ? qsTr("What the + in the tab bar opens. Apps that can be your home appear here when you install them.")
                          : qsTr("What the + in the tab bar opens.")
                    font.pixelSize: Theme.typography.secondaryText
                    color: Theme.palette.textSecondary
                }

                Repeater {
                    model: [{ name: "", displayName: qsTr("Basecamp home"), iconPath: "" }].concat(root.homeCandidates)

                    delegate: RowLayout {
                        id: homeRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.spacing.small

                        LogosRadioButton {
                            objectName: "appearance.home." + (homeRow.modelData.name || "basecamp")
                            Accessible.name: homeRow.modelData.displayName
                            checked: root.homeApp === homeRow.modelData.name
                            onClicked: root.homeSelectRequested(homeRow.modelData.name)
                        }
                        LogosTile {
                            visible: homeRow.modelData.name !== ""
                            Layout.preferredWidth: 28
                            Layout.preferredHeight: 28
                            label: homeRow.modelData.name
                            source: homeRow.modelData.iconPath || ""
                            fallbackColor: Theme.palette.surfaceRaised
                            tileSize: 28
                            interactive: false
                        }
                        LogosText {
                            Layout.fillWidth: true
                            text: homeRow.modelData.displayName
                            font.pixelSize: Theme.typography.primaryText
                            color: Theme.palette.text
                            elide: Text.ElideRight
                            TapHandler { onTapped: root.homeSelectRequested(homeRow.modelData.name) }
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: root.runningShell === "basecampium"
                Layout.preferredHeight: Theme.size.borderWidth
                color: Theme.palette.borderSubtle
            }

            // The shortcut is WorkspaceArea's Ctrl+Shift+L; Qt maps Ctrl to Cmd on macOS.
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.tiny

                LogosText {
                    objectName: "appearance.dockedLayout.title"
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("Docked layout (experimental)")
                    font.pixelSize: Theme.typography.subtitleText
                    font.weight: Theme.typography.weightMedium
                    color: Theme.palette.text
                }
                LogosText {
                    objectName: "appearance.dockedLayout.description"
                    text: qsTr("With two or more apps open, press %1 to show them side by side, and again to go back to tabs. You can drag apps to rearrange them. This mode isn't feature complete yet and you may run into layout issues; your arrangement resets each time you switch.")
                          .arg(Qt.platform.os === "osx" ? "⇧⌘L" : "Ctrl+Shift+L")
                    font.pixelSize: Theme.typography.secondaryText
                    color: Theme.palette.textSecondary
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }
        }
    }

    LogosToast {
        id: toast
        objectName: "appearance.toast"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.spacing.large
        width: Math.min(parent.width - Theme.spacing.large * 2, 480)
        severity: LogosNotice.Success
    }

    LogosWarningDialog {
        id: removeDialog
        objectName: "appearance.removeDialog"
        preferredWidth: 420
        title: d.pendingRemove ? qsTr("Remove “%1”?").arg(d.pendingRemove.name) : ""
        message: d.pendingRemove && d.pendingRemove.id === Theme.currentTheme
                 ? qsTr("It's the theme in use, so Basecamp switches back to Dark. You can add it again from its file.")
                 : qsTr("You can add it again from its file.")

        leftActions: [
            LogosButton {
                objectName: "appearance.removeDialog.cancel"
                text: qsTr("Cancel")
                onClicked: removeDialog.close()
            }
        ]
        rightActions: [
            LogosButton {
                objectName: "appearance.removeDialog.confirm"
                text: qsTr("Remove")
                variant: LogosButton.Variant.Primary
                onClicked: {
                    d.removedWasCurrent = d.pendingRemove.id === Theme.currentTheme
                    root.removeRequested(d.pendingRemove.id)
                    removeDialog.close()
                }
            }
        ]
    }
}
