import QtQuick

// Notifications test fixture: posts basecamp.notifications.post when asked
// (the inspector calls post(); a person presses the button). `lastResult`
// holds "ok:<id>" or the error code, for the tests to read.
Rectangle {
    id: root
    objectName: "notifyDemoRoot"
    color: "#1e1e1e"

    property string lastResult: ""
    property int sent: 0

    function post(title, body, level, tag) {
        root.lastResult = ""
        logos.request("basecamp.notifications.post",
                      ({ title: title, body: body || "", level: level || "info", tag: tag || "" }),
                      function (res) {
                          root.lastResult = res.ok ? "ok:" + (res.data ? res.data.id : "?") : res.error
                      })
    }

    Text {
        anchors.centerIn: parent
        color: "#ffffff"
        text: "Station Finder (test fixture)\nTap to post \"New station\"\n" + root.lastResult
        horizontalAlignment: Text.AlignHCenter
    }
    MouseArea {
        anchors.fill: parent
        onClicked: { root.sent++; root.post("New station", "Parallel Society Radio", "info", "stations") }
    }
}
