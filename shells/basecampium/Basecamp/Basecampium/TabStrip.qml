pragma ComponentBehavior: Bound

import QtQuick
import Logos.Controls
import Logos.Theme

// Basecampium's tab bar: the New tab (Basecamp's home), a tab for each open
// app, and Settings while it shows. The tab of what shows is marked; a click
// asks Basecamp to show it. It reads and asks Basecamp's frame service
// (`frame`) and nothing else.
LogosSurface {
    id: root
    objectName: "basecampium.tabStrip"
    slot: "background"
    color: Theme.palette.background
    implicitHeight: bar.implicitHeight
    // `picture`, the theme's, is set by the shell (ShellPicture).

    QtObject {
        id: d

        // What Basecamp shows, as the tabs name it (each tab's `key`): the
        // app in front ("" for the home), the section's app, or Settings.
        readonly property string shownKey: frame.section === "settings" ? "section:settings"
                                         : frame.section === "workspace" ? frame.front
                                         : frame.sectionApp(frame.section)
        // Its tab; -1 while it has none yet: an app on its way.
        readonly property int shownIndex: {
            const tabs = bar.contentChildren
            for (let i = 0; i < tabs.length; ++i) {
                if (tabs[i].key === shownKey)
                    return i
            }
            return -1
        }

        function showHome() {
            frame.go("workspace")
            frame.bringToFront("")
        }

        function show(name, section) {
            if (section === "workspace") {
                frame.go("workspace")
                frame.bringToFront(name)
            } else {
                frame.go(section)
            }
        }

        // A click marks the tab at once; what Basecamp shows decides.
        function follow() {
            bar.currentIndex = Qt.binding(function() { return d.shownIndex })
        }
    }

    LogosTabBar {
        id: bar
        objectName: "basecampium.tabBar"
        // As wide as its tabs, from the left; past the strip it scrolls.
        x: Theme.spacing.small
        width: Math.min(contentWidth + leftPadding + rightPadding, root.width - 2 * Theme.spacing.small)
        anchors.bottom: parent.bottom
        currentIndex: d.shownIndex

        LogosTabButton {
            readonly property string key: ""
            objectName: "basecampium.newTab"
            text: qsTr("New tab")
            onClicked: {
                d.showHome()
                d.follow()
            }
        }

        Repeater {
            model: frame.apps

            LogosTabButton {
                required property string name
                required property string title
                required property string section
                readonly property string key: name
                objectName: "basecampium.tab." + name
                text: title
                onClicked: {
                    d.show(name, section)
                    d.follow()
                }
            }
        }

        // Settings has no app of its own: its tab is there while it shows.
        Repeater {
            model: frame.section === "settings" ? 1 : 0

            LogosTabButton {
                readonly property string key: "section:settings"
                objectName: "basecampium.tab.settings"
                text: qsTr("Settings")
            }
        }
    }
}
