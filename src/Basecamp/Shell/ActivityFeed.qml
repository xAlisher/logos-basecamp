pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons

// What happened in this Basecamp, newest first: installs, updates, removals,
// apps that stopped or couldn't open, going offline and back (ActivityLog).
// Data in, signals out: the shell owns the log.
//   entries  ActivityLog.entries: [{ kind, time, app, title, detail }]
//   apps     backend.launcherApps, for each entry's app icon
//   scrolls  true: the list scrolls in the height it is given (the panel);
//            false: it is as tall as its rows (inside a page that scrolls)
//   closable a close button beside Clear (the panel)
ColumnLayout {
    id: root

    property var entries: []
    property var apps: []
    property bool scrolls: true
    property bool closable: false

    signal clearRequested()
    signal closeRequested()

    spacing: Theme.spacing.small

    function appOf(name) {
        for (const a of root.apps) if (a.name === name) return a
        return {}
    }
    function ago(ms) {
        const s = Math.max(0, Math.floor((Date.now() - ms) / 1000))
        if (s < 60) return qsTr("just now")
        if (s < 3600) return qsTr("%1 min ago").arg(Math.floor(s / 60))
        if (s < 86400) return qsTr("%1 h ago").arg(Math.floor(s / 3600))
        return new Date(ms).toLocaleDateString(Qt.locale(), Locale.ShortFormat)
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacing.small
        LogosText {
            Layout.fillWidth: true
            text: qsTr("Activity")
            font.pixelSize: root.closable ? Theme.typography.subtitleText : Theme.typography.secondaryText
            font.weight: Theme.typography.weightMedium
            color: root.closable ? Theme.palette.text : Theme.palette.textSecondary
        }
        LogosLink {
            objectName: root.objectName + ".clear"
            visible: root.entries.length > 0
            text: qsTr("Clear")
            underline: false
            onActivated: root.clearRequested()
        }
        LogosIconButton {
            objectName: root.objectName + ".close"
            visible: root.closable
            iconSource: LogosIcons.close
            flat: true
            Accessible.name: qsTr("Close Activity")
            onClicked: root.closeRequested()
        }
    }

    LogosText {
        objectName: root.objectName + ".empty"
        visible: root.entries.length === 0
        Layout.fillWidth: true
        text: qsTr("Nothing yet. Installs, updates and apps that stop show up here.")
        color: Theme.palette.textTertiary
        font.pixelSize: Theme.typography.secondaryText
        wrapMode: Text.Wrap
    }

    ListView {
        id: list
        objectName: root.objectName + ".list"
        Layout.fillWidth: true
        Layout.fillHeight: root.scrolls
        Layout.preferredHeight: root.scrolls ? -1 : contentHeight
        interactive: root.scrolls
        clip: true
        spacing: Theme.spacing.tiny
        model: root.entries
        boundsBehavior: Flickable.StopAtBounds

        delegate: Rectangle {
            id: entry
            required property var modelData
            required property int index
            objectName: root.objectName + ".entry." + index
            width: ListView.view.width
            implicitHeight: row.implicitHeight + Theme.spacing.small * 2
            radius: Theme.spacing.radiusLarge
            color: Theme.palette.backgroundSecondary

            RowLayout {
                id: row
                anchors.fill: parent
                anchors.margins: Theme.spacing.small
                spacing: Theme.spacing.small

                // Its own size: at touch density the tile keeps 32 px inside a
                // transparent margin.
                LogosTile {
                    Layout.alignment: Qt.AlignTop
                    visible: entry.modelData.app !== ""
                    readonly property var app: root.appOf(entry.modelData.app)
                    label: app.displayName || entry.modelData.app
                    source: app.iconPath || ""
                    insetArtwork: app.supportsFullBleedIcon !== true
                    fallbackColor: Theme.palette.surfaceRaised
                    tileSize: Theme.size.controlSmall
                    interactive: false
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    LogosText {
                        Layout.fillWidth: true
                        text: entry.modelData.title
                        color: entry.modelData.kind === "error" ? Theme.palette.error : Theme.palette.text
                        font.pixelSize: Theme.typography.primaryText
                        wrapMode: Text.Wrap
                    }
                    LogosText {
                        Layout.fillWidth: true
                        visible: (entry.modelData.detail || "") !== ""
                        text: entry.modelData.detail || ""
                        color: Theme.palette.textSecondary
                        font.pixelSize: Theme.typography.secondaryText
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                    }
                    LogosText {
                        text: root.ago(entry.modelData.time)
                        color: Theme.palette.textTertiary
                        font.pixelSize: Theme.typography.secondaryText
                    }
                }
            }
        }
    }
}
