import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons

// A home widget an installed app provides (docs/custom-shell/WIDGETS.md): the
// shell's chrome (the app's tile and installed name, the widget's title, a
// ⋯ menu with Open <App> and Remove) around the "glance" the app last sent,
// drawn with the design system's parts only. The app picks words and a tone,
// nothing else. With no state from the running app it says "Open <App> to
// see this" (G8). Data in, signals out: the page sends the button and opens
// the app.
ColumnLayout {
    id: root

    // One row of the host's appWidgets: { app, id, title, live, state?,
    // updated?, busy, failed }.
    property var widget: ({})
    // The installed app as home shows it: its name and tile.
    property string appName: ""
    property url appIcon: ""
    property bool appFullBleed: false

    signal openRequested
    signal actionRequested(string action)
    signal removeRequested

    readonly property bool live: widget.live === true
    readonly property var glance: live && widget.state ? widget.state : ({})
    readonly property string busy: widget.busy || ""

    function toneColor(tone) {
        return tone === "good" ? Theme.palette.success : tone === "warning" ? Theme.palette.warning : tone === "bad" ? Theme.palette.error : Theme.palette.textTertiary;
    }

    spacing: Theme.spacing.small

    // The card (outside its buttons) opens the app.
    TapHandler {
        onTapped: root.openRequested()
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacing.small

        LogosTile {
            objectName: "appWidget.tile"
            label: root.appName
            source: root.appIcon
            fallbackColor: Theme.palette.surfaceRaised
            insetArtwork: !root.appFullBleed
            interactive: false
            tileSize: Theme.size.controlXSmall
        }
        LogosText {
            objectName: "appWidget.title"
            text: root.widget.title || ""
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: Theme.typography.secondaryText
            font.weight: Theme.typography.weightMedium
            color: Theme.palette.textSecondary
        }
        LogosText {
            objectName: "appWidget.app"
            Layout.fillWidth: true
            text: root.appName
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: Theme.typography.secondaryText
            color: Theme.palette.textTertiary
        }
        LogosBadge {
            objectName: "appWidget.status"
            visible: root.glance.status !== undefined
            text: root.glance.status ? root.glance.status.text : ""
            color: root.toneColor(root.glance.status ? root.glance.status.tone : "")
        }
        LogosIconButton {
            id: more
            objectName: "appWidget.more"
            implicitWidth: Theme.size.touchTarget
            implicitHeight: Theme.size.touchTarget
            iconSource: LogosIcons.more
            flat: true
            Accessible.name: qsTr("More for %1").arg(root.widget.title || "")
            onClicked: menu.popup(more, 0, more.height)
            LogosMenu {
                id: menu
                objectName: "appWidget.menu"
                LogosMenuItem {
                    objectName: "appWidget.menu.open"
                    text: qsTr("Open %1").arg(root.appName)
                    onTriggered: root.openRequested()
                }
                LogosMenuItem {
                    objectName: "appWidget.menu.remove"
                    text: qsTr("Remove")
                    onTriggered: root.removeRequested()
                }
            }
        }
    }

    // ── No state from the running app ───────────────────────────────────
    LogosText {
        objectName: "appWidget.placeholder"
        visible: !root.live
        Layout.fillWidth: true
        text: qsTr("Open %1 to see this").arg(root.appName)
        textFormat: Text.PlainText
        color: Theme.palette.textSecondary
        font.pixelSize: Theme.typography.secondaryText
        wrapMode: Text.Wrap
    }
    LogosButton {
        objectName: "appWidget.open"
        visible: !root.live
        compact: true
        text: qsTr("Open")
        onClicked: root.openRequested()
    }

    // ── The glance ──────────────────────────────────────────────────────
    LogosText {
        objectName: "appWidget.headline"
        visible: root.live && !!root.glance.headline
        Layout.fillWidth: true
        text: root.glance.headline || ""
        textFormat: Text.PlainText
        elide: Text.ElideRight
        font.pixelSize: Theme.typography.panelTitleText
        font.weight: Theme.typography.weightMedium
    }
    LogosText {
        objectName: "appWidget.detail"
        visible: root.live && !!root.glance.detail
        Layout.fillWidth: true
        text: root.glance.detail || ""
        textFormat: Text.PlainText
        elide: Text.ElideRight
        font.pixelSize: Theme.typography.secondaryText
        color: Theme.palette.textSecondary
    }
    Repeater {
        model: root.live ? root.glance.rows || [] : []
        delegate: RowLayout {
            required property var modelData
            required property int index
            Layout.fillWidth: true
            spacing: Theme.spacing.small
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                LogosText {
                    objectName: "appWidget.row." + index + ".title"
                    Layout.fillWidth: true
                    text: modelData.title || ""
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                }
                LogosText {
                    objectName: "appWidget.row." + index + ".subtitle"
                    visible: !!modelData.subtitle
                    Layout.fillWidth: true
                    text: modelData.subtitle || ""
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.pixelSize: Theme.typography.secondaryText
                    color: Theme.palette.textSecondary
                }
            }
            LogosText {
                objectName: "appWidget.row." + index + ".trailing"
                visible: !!modelData.trailing
                text: modelData.trailing || ""
                textFormat: Text.PlainText
                font.pixelSize: Theme.typography.secondaryText
                color: Theme.palette.textSecondary
            }
        }
    }
    LogosText {
        objectName: "appWidget.failed"
        visible: root.live && !!root.widget.failed
        Layout.fillWidth: true
        text: qsTr("Couldn't %1").arg(root.widget.failed || "")
        textFormat: Text.PlainText
        elide: Text.ElideRight
        font.pixelSize: Theme.typography.secondaryText
        color: Theme.palette.error
    }
    RowLayout {
        visible: root.live && (root.glance.actions || []).length > 0
        spacing: Theme.spacing.small
        Repeater {
            model: root.live ? root.glance.actions || [] : []
            delegate: LogosButton {
                required property var modelData
                objectName: "appWidget.action." + modelData.id
                compact: true
                text: modelData.label
                // Busy until the app answers (10 s at most, the host's rule).
                enabled: root.busy === ""
                onClicked: root.actionRequested(modelData.id)
            }
        }
        LogosSpinner {
            objectName: "appWidget.busy"
            visible: root.busy !== ""
            running: visible
        }
    }
    LogosText {
        objectName: "appWidget.updated"
        visible: root.live && !!root.widget.updated
        text: root.widget.updated ? qsTr("Updated %1").arg(Qt.formatTime(new Date(root.widget.updated), "hh:mm")) : ""
        font.pixelSize: Theme.typography.secondaryText
        color: Theme.palette.textTertiary
    }
}
