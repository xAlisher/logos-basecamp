import QtQuick
import QtQuick.Layouts
import Logos.Theme
import Logos.Controls

// Prototype stub: a second app answering rln.membership.get.
Rectangle {
    id: root
    objectName: "keycardStub.root"
    color: Theme.palette.background

    readonly property var backend: logos.module("keycard_membership_stub")
    property bool ready: false
    Connections {
        target: logos
        function onViewModuleReadyChanged(moduleName, isReady) {
            if (moduleName === "keycard_membership_stub") root.ready = isReady && root.backend !== null
        }
    }
    Component.onCompleted: root.ready = root.backend !== null && logos.isViewModuleReady("keycard_membership_stub")

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spacing.large
        spacing: Theme.spacing.medium
        LogosText {
            text: qsTr("Keycard membership (stub)")
            font.pixelSize: Theme.typography.panelTitleText
            font.weight: Theme.typography.weightBold
        }
        LogosText {
            objectName: "keycardStub.request"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: root.ready && root.backend.request !== "" ? root.backend.request
                                                            : qsTr("No request yet.")
        }
        LogosText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Theme.palette.textSecondary
            text: qsTr("A stand-in for an app that would pay for a membership with a Keycard. It does nothing else.")
        }
        Item { Layout.fillHeight: true }
    }
}
