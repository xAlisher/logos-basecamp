import QtQuick
import Logos.Controls

// A tab's menu, over the whole shell: the tab bar's own view is only as tall
// as its tabs. Shown by the frame while it is open.
Item {
    id: root
    objectName: "basecampium.tabMenu"

    // Set by the frame as it opens: the tab it is of, and what applies to it.
    property string key: ""
    property bool closable: false
    property bool hasOthers: false
    property bool hasTabsAfter: false

    signal closeRequested(string key)
    signal closeOthersRequested(string key)
    signal closeAfterRequested(string key)
    signal dismissed()

    function open(x, y) {
        menu.popup(root, x, y)
    }

    LogosMenu {
        id: menu
        objectName: "basecampium.tabMenu.menu"
        onClosed: root.dismissed()

        LogosMenuItem {
            objectName: "basecampium.tabMenu.close"
            text: qsTr("Close")
            enabled: root.closable
            onTriggered: root.closeRequested(root.key)
        }
        LogosMenuItem {
            objectName: "basecampium.tabMenu.closeOthers"
            text: qsTr("Close other tabs")
            enabled: root.hasOthers
            onTriggered: root.closeOthersRequested(root.key)
        }
        LogosMenuItem {
            objectName: "basecampium.tabMenu.closeAfter"
            text: qsTr("Close tabs to the right")
            enabled: root.hasTabsAfter
            onTriggered: root.closeAfterRequested(root.key)
        }
    }
}
