import QtQuick
import QtQuick.Controls

import Logos.Theme
import Logos.Controls

// A filter pill (home's type pills, the Activity panel's): checkable,
// controlSmall tall to the eye; under Theme.touch the tap area stays one touch
// target tall around it.
AbstractButton {
    id: pillButton
    hoverEnabled: true
    implicitHeight: Theme.touch ? Theme.size.touchTarget : Theme.size.controlSmall
    implicitWidth: pillLabel.implicitWidth + leftPadding + rightPadding
    leftPadding: Theme.spacing.medium
    rightPadding: Theme.spacing.medium
    Accessible.name: pillButton.text
    Accessible.checkable: true
    Accessible.checked: pillButton.checked
    background: Item {
      Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: Theme.size.controlSmall
        radius: Theme.spacing.radiusPill
        color: pillButton.checked ? Theme.palette.primary
             : pillButton.hovered ? Theme.palette.backgroundTertiary : Theme.palette.backgroundSecondary
        border.width: pillButton.visualFocus ? Theme.size.focusWidth : Theme.size.borderWidth
        border.color: pillButton.visualFocus ? Theme.palette.focus : Theme.palette.borderSubtle
      }
    }
    contentItem: LogosText {
        id: pillLabel
        text: pillButton.text
        verticalAlignment: Text.AlignVCenter
        color: pillButton.checked ? Theme.palette.primaryForeground : Theme.palette.text
        font.pixelSize: Theme.typography.secondaryText
    }
}
