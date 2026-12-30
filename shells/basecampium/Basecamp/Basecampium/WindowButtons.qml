import QtQuick
import Logos.Controls
import Logos.Icons
import Logos.Theme
import Basecamp.Icons

// The window's buttons, at the end of the tab bar, over whatever covers the
// shell. As wide as the window, for the design system's sizes to follow it;
// the shell masks it to buttonsWidth. A title bar's buttons, so none takes the
// keyboard's focus: the system has keys for them.
Item {
    id: root
    objectName: "basecampium.windowButtons"

    // Set by the shell.
    property bool maximized: false
    readonly property real buttonsWidth: buttons.width + buttons.anchors.rightMargin

    signal minimizeRequested()
    signal maximizeRequested()
    signal closeRequested()

    component WindowButton: LogosIconButton {
        size: Theme.size.controlSmall
        iconSize: 12
        flat: !isActive
        focusPolicy: Qt.NoFocus
        activeFocusOnTab: false
        // The design system's takes it on a press, whatever its policy.
        onActiveFocusChanged: if (activeFocus) focus = false
    }

    Row {
        id: buttons
        anchors.right: parent.right
        // For touch each has a margin of its own.
        anchors.rightMargin: Theme.touch ? 0 : Theme.spacing.small
        // On the line of the tabs, which stand on the row's lower edge.
        y: parent.height - (Theme.controls.browserTab.height + height) / 2

        WindowButton {
            objectName: "windowButtons.minimize"
            Accessible.name: qsTr("Minimize")
            iconSource: BasecampIcons.windowMinimize
            onClicked: root.minimizeRequested()
        }
        WindowButton {
            objectName: "windowButtons.maximize"
            Accessible.name: root.maximized ? qsTr("Restore") : qsTr("Maximize")
            iconSource: root.maximized ? BasecampIcons.windowRestore : BasecampIcons.windowMaximize
            onClicked: root.maximizeRequested()
        }
        WindowButton {
            objectName: "windowButtons.close"
            Accessible.name: qsTr("Close")
            iconSource: BasecampIcons.windowClose
            onClicked: root.closeRequested()
        }
    }
}
