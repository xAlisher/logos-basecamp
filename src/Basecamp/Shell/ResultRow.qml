import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Basecamp.Installer

import "SearchHighlight.js" as Highlight

// One search result, in home's dropdown (SearchSuggestions) and on the full
// results page: its tile, its title with the match marked (#46), and what it
// offers (#32): Running (open now), Open, or Install (from the catalog). What
// an app published carries its app's tile and the app's name as Basecamp
// knows it (`result.source`), never a name the object gives itself (G1).
// The whole row does the same as its button.
//
// Data in: `result` { key, title, subtitle, icon, fullBleed, glyph, state,
// source, typeName }, `typed` (what to mark), `highlighted` (the dropdown's
// current row). Signal out: activated().
AbstractButton {
    id: row

    required property var result
    property string typed: ""
    property bool highlighted: false

    signal activated()

    readonly property string state: result.state
    readonly property bool running: state === "running"
    readonly property bool available: state === "available"
    readonly property bool object: state === "object"
    // What an app published: who published it, then its own line.
    readonly property string secondLine: object
        ? [result.source || "", result.subtitle || ""].filter(s => s !== "").join(" · ")
        : (result.subtitle || "")

    implicitHeight: Math.max(Theme.size.controlLarge + Theme.spacing.small * 2,
                             Theme.touch ? Theme.size.touchTarget : 0)
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.name: row.result.title + ", " + stateLabel.text
    onClicked: row.activated()
    Keys.onReturnPressed: row.activated()
    Keys.onEnterPressed: row.activated()

    background: Rectangle {
        radius: Theme.spacing.radiusLarge
        color: row.pressed ? Theme.palette.backgroundTertiary
             : row.hovered || row.activeFocus || row.highlighted ? Theme.palette.backgroundMuted : "transparent"
        // The arrow keys' row carries the focus ring too: a fill alone was
        // barely visible.
        // As the focused search field: 1 px, primary.
        border.width: row.activeFocus || row.highlighted ? Theme.size.borderWidth : 0
        border.color: Theme.palette.primary
    }

    contentItem: RowLayout {
        spacing: Theme.spacing.medium
        Item {
            Layout.leftMargin: Theme.spacing.small
            implicitWidth: Theme.size.controlLarge
            implicitHeight: Theme.size.controlLarge
            Rectangle {
                anchors.fill: parent
                visible: row.result.glyph !== ""
                radius: Theme.spacing.radiusMedium
                color: Theme.palette.surfaceRaised
                LogosIcon {
                    anchors.centerIn: parent
                    width: Theme.size.iconMedium
                    height: Theme.size.iconMedium
                    source: row.result.glyph
                    color: Theme.palette.text
                }
            }
            LogosTile {
                anchors.centerIn: parent
                visible: row.result.glyph === ""
                label: row.result.source || row.result.title
                source: row.result.icon || ""
                fallbackColor: Theme.palette.surfaceRaised
                insetArtwork: !row.result.fullBleed
                interactive: false
                tileSize: Theme.size.controlLarge
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            LogosText {
                Layout.fillWidth: true
                textFormat: Text.StyledText
                text: Highlight.mark(row.result.title, row.typed, String(Theme.palette.primary))
                font.pixelSize: Theme.typography.primaryText
                elide: Text.ElideRight
            }
            LogosText {
                Layout.fillWidth: true
                visible: row.secondLine !== ""
                textFormat: Text.StyledText
                text: Highlight.mark(row.secondLine, row.typed, String(Theme.palette.primary))
                color: Theme.palette.textSecondary
                font.pixelSize: Theme.typography.secondaryText
                elide: Text.ElideRight
            }
        }
        LogosText {
            id: stateLabel
            visible: row.running || row.object
            Layout.rightMargin: Theme.spacing.small
            text: row.object ? row.result.typeName || ""
                : row.running ? qsTr("Running")
                : row.available ? Stages.actionWord(Types.RowAction.Install) : qsTr("Open")
            color: Theme.palette.textSecondary
            font.pixelSize: Theme.typography.secondaryText
        }
        LogosButton {
            visible: !row.running && !row.object
            Layout.rightMargin: Theme.spacing.small
            focusPolicy: Qt.NoFocus
            text: stateLabel.text
            onClicked: row.activated()
        }
    }
}
