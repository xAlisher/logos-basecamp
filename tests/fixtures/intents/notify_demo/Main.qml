import QtQuick

// Notifications test fixture: posts basecamp.notifications.post when asked
// (the inspector calls post(); a person presses the button). `lastResult`
// holds "ok:<id>" or the error code, for the tests to read.
// post(title, body, level, tag, important, action): important unless
// `important` is false (a new station is worth hearing while elsewhere);
// `action` only with important. The button posts one of each weight in turn.
Rectangle {
    id: root
    objectName: "notifyDemoRoot"
    color: "#1e1e1e"

    property string lastResult: ""
    property int sent: 0

    function post(title, body, level, tag, important, action) {
        root.lastResult = ""
        const n = { title: title, body: body || "", level: level || "info", tag: tag || "" }
        if (important !== false) n.important = true
        if (important !== false && action) n.action = action
        logos.request("basecamp.notifications.post", n,
                      function (res) {
                          root.lastResult = res.ok ? "ok:" + (res.data ? res.data.id : "?") : res.error
                      })
    }

    Text {
        anchors.centerIn: parent
        color: "#ffffff"
        text: "Station Finder (test fixture)\nTap: an important one, then one with Listen, then activity\n" + root.lastResult
        horizontalAlignment: Text.AlignHCenter
    }
    MouseArea {
        anchors.fill: parent
        onClicked: {
            const k = root.sent++ % 3
            if (k === 0) root.post("New station", "Parallel Society Radio", "info", "stations")
            else if (k === 1) root.post("Your station is live", "3 listeners waiting", "info", "live", true, "Listen")
            else root.post("Station list synced", "", "info", "sync", false)
        }
    }
}
