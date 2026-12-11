import QtQuick

// Search objects test fixture: publishes a few transactions, an account and
// a message for home's typed search when it opens (the inspector can call
// publish() and retract() too). `lastResult` holds "ok:<n>" or the error code.
Rectangle {
    id: root
    objectName: "objectsDemoRoot"
    color: "#1e1e1e"

    property string lastResult: ""

    function publish() {
        const now = Date.now()
        const hour = 3600 * 1000
        root.lastResult = ""
        logos.request("basecamp.objects.publish", ({ objects: [
            { key: "tx-1", type: "transaction", title: "Sent 0.25 LGX to Ada",
              subtitle: "Confirmed", time: now - hour,
              fields: { direction: "out", status: "done", amount: "0.25", unit: "LGX", counterparty: "Ada" } },
            { key: "tx-2", type: "transaction", title: "Received 1.5 LGX from Station Fund",
              subtitle: "Pending", time: now - 2 * hour,
              fields: { direction: "in", status: "pending", amount: "1.5", unit: "LGX", counterparty: "Station Fund" } },
            { key: "acct-main", type: "account", title: "Main account", subtitle: "12.40 LGX",
              keywords: ["wallet", "balance"],
              fields: { name: "Main", balance: { amount: "12.40", unit: "LGX" } } },
            { key: "msg-1", type: "message", title: "Ada", subtitle: "Thanks for the LGX, see you at the station",
              time: now - 3 * hour, fields: { senderName: "Ada", text: "Thanks for the LGX, see you at the station" } }
        ] }), function (res) {
            root.lastResult = res.ok ? "ok:" + (res.data && res.data.ids ? res.data.ids.length : "?") : res.error
        })
    }
    function retract() {
        logos.request("basecamp.objects.retract", ({ all: true }), function (res) {
            root.lastResult = res.ok ? "retracted" : res.error
        })
    }
    Component.onCompleted: publish()

    Text {
        anchors.centerIn: parent
        color: "#ffffff"
        text: "Pocket Wallet (test fixture)\nPublishes 4 objects for search\n" + root.lastResult
        horizontalAlignment: Text.AlignHCenter
    }
}
