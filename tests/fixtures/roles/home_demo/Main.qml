import QtQuick

// App-roles fixture (docs/experiments/APP-ROLES.md): provides home.show, so
// Settings > Appearance > Home lists it, and a New tab opens it once picked.
Rectangle {
    objectName: "homeDemoRoot"
    color: "#14213d"

    Column {
        anchors.centerIn: parent
        spacing: 12
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Home Demo"
            color: "#fca311"
            font.pixelSize: 40
            font.bold: true
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "A New tab opens this app: it is your home."
            color: "#e5e5e5"
            font.pixelSize: 16
        }
    }
}
