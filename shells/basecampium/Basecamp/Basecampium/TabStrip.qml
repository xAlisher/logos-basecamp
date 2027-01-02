pragma ComponentBehavior: Bound

import QtQuick
import Logos.Controls
import Logos.Icons
import Logos.Theme
import Basecamp.Icons

// Basecampium's tab bar: a tab for each app open and each section shown, and
// the + for the New tab, Basecamp's home. It draws the frame's tabs
// (BasecampiumTabs), words those of Basecamp's own sections, and says what the
// person asks for; the frame decides.
LogosSurface {
    id: root
    objectName: "basecampium.tabStrip"

    // Set by the frame.
    property var tabs: null
    signal tabClicked(string key)
    signal closeRequested(string key)
    signal newTabRequested()
    // Dragged to the place of the tab at `row`.
    signal moveRequested(string key, int row)
    // What a tab's title cut off, or the +, says: below a place in this view,
    // or hidden, without text. This view is too low for it.
    signal tooltipRequested(string text, real x, real y)
    // At a place in this view.
    signal menuRequested(string key, real x, real y)

    slot: "background"
    color: Theme.palette.background
    implicitHeight: bar.implicitHeight
    // `picture`, the theme's, is set by the shell (ShellPicture).

    QtObject {
        id: d

        // macOS's window buttons lie over the window's top left: room for
        // them above the tabs, as Legacy's sidebar leaves.
        readonly property int systemTitleBarPadding: Qt.platform.os === "osx" ? 30 : 0

        // As Legacy's sidebar has them; a glyph takes the tab's text colour.
        readonly property var sections: ({
            workspace: { title: qsTr("New tab"), icon: BasecampIcons.tents, glyph: false },
            app_manager: { title: qsTr("Applications"), icon: LogosIcons.dashboard, glyph: true },
            package_manager: { title: qsTr("Package Manager"), icon: LogosIcons.modules, glyph: true },
            settings: { title: qsTr("Settings"), icon: LogosIcons.settings, glyph: true }
        })
    }

    LogosBrowserTabBar {
        id: bar
        objectName: "basecampium.tabBar"
        anchors.fill: parent
        topPadding: Theme.controls.browserTabBar.paddingTop + d.systemTitleBarPadding
        Accessible.name: qsTr("Open apps")
        onNewTabRequested: root.newTabRequested()
        onMoveRequested: (from, to) => {
            // Null for one that went as it was dropped.
            const tab = openTabs.itemAt(from)
            if (tab) root.moveRequested(tab.key, to)
        }
        showToolTips: false
        onToolTipRequested: (text, item) => {
            const at = item ? item.mapToItem(root, item.width / 2, item.height + Theme.spacing.small)
                            : Qt.point(0, 0)
            root.tooltipRequested(text, at.x, at.y)
        }

        Repeater {
            id: openTabs
            model: root.tabs

            LogosBrowserTab {
                id: tab

                required property string key
                required property string title
                required property string iconPath
                required property string section
                required current
                readonly property bool isNewTab: section === "workspace"
                readonly property var own: d.sections[section]

                objectName: isNewTab ? "basecampium.newTab" : "basecampium.tab." + (section || key)
                text: own ? own.title : title
                iconSource: own ? own.icon : iconPath
                iconColor: !own || !own.glyph ? "transparent"
                         : current ? Theme.controls.browserTab.textCurrent : Theme.controls.browserTab.text
                // The one app that starts now, or next; those in the queue wait.
                busy: !own && frame.loadingApps[0] === key
                // The last tab stays: a window has one.
                closable: !isNewTab || openTabs.count > 1
                onClicked: root.tabClicked(key)
                onCloseRequested: root.closeRequested(key)
                // A finger's right click.
                onPressAndHold: openMenu(pressX, pressY)
                Keys.onPressed: event => {
                    if (event.key !== Qt.Key_Menu && (event.key !== Qt.Key_F10 || event.modifiers !== Qt.ShiftModifier))
                        return
                    event.accepted = true
                    openMenu(0, height)
                }

                function openMenu(x: real, y: real) {
                    const at = mapToItem(root, x, y)
                    root.menuRequested(key, at.x, at.y)
                }

                // Not a TapHandler, to which a finger's tap is a click of any
                // button.
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.RightButton
                    onClicked: mouse => tab.openMenu(mouse.x, mouse.y)
                }
            }
        }
    }
}
