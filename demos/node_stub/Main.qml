import QtQuick
import QtQuick.Layouts
import Logos.Theme
import Logos.Controls

// Node (demo): a simulated Logos blockchain node for experiment demos.
//
// Nothing here touches a chain. A fast clock drives a small state machine
// (starting -> catching up -> online, peers lost, back online), blocks, the
// leader lottery, PoW mining and epochs, and every event a real node would
// make worth telling a person goes out the way a real app would send it:
//
//   important  basecamp.notifications.post  node online / offline (Open),
//              + important: true            leader rewards ready (Claim),
//                                           a claim that failed (Retry),
//                                           claimed by auto-claim
//   activity   basecamp.notifications.post  a claim the person made here
//   feed       basecamp.objects.publish     epoch started, block proposed,
//                                           mining reward claimed
//   log only   (this page)                  everything, with the answer
//
// The rules (docs/experiments/NOTIFICATIONS.md, "Proposal"): important when the
// person would want to hear it while elsewhere, an action only when there is
// something to do, and the outcome posted under the same tag resolves it
// ("Back online" resolves "lost its peers", "Claimed" resolves "ready").
//
// Each event is also a `nodeEvent(name, data)` signal and a console line
// "node_stub event {json}", so a test or another demo can follow it.
// Demo buttons force the rare events (win a block, lose peers, next epoch).
Rectangle {
    id: root
    objectName: "nodeStubRoot"
    color: Theme.palette.background

    signal nodeEvent(string name, var data)

    // ---- the simulated node -------------------------------------------------
    readonly property int slotsPerEpoch: 360        // a real epoch is far longer
    readonly property int slotsPerBlock: 10
    readonly property real leaderChance: 0.05       // per block while online
    readonly property int powEverySlots: 70
    readonly property real voucherReward: 12.5      // LGO per leader voucher
    readonly property real claimFee: 0.8            // LGO per claim transaction
    readonly property real powReward: 3.2

    property int speed: 1                           // 1 or 4
    property string state_: "stopped"               // stopped starting catching_up online offline
    property int slot: 0
    property int epoch: 0
    property int blockHeight: 0
    property int tipHeight: 0
    property int peers: 0
    property int pendingVouchers: 0                 // won this epoch, claimable from the next
    property int claimableVouchers: 0
    property bool claiming: false
    property bool autoClaimLeader: false
    property int autoClaimAtSlot: -1                // random slot in this epoch
    property real balance: 0
    property int blocksProposed: 0
    property int _stateTicks: 0
    property int _posted: 0

    readonly property string stateLabel: ({
        stopped: "Stopped", starting: "Starting", catching_up: "Catching up",
        online: "Online", offline: "No peers" })[state_]
    readonly property color stateColor: state_ === "online" ? Theme.palette.success
        : state_ === "offline" ? Theme.palette.error
        : state_ === "stopped" ? Theme.palette.textTertiary : Theme.palette.warning
    readonly property int epochSlot: slot % slotsPerEpoch

    function lgo(v) { return v.toLocaleString(Qt.locale("en_US"), "f", 1) + " LGO" }

    // ---- where an event goes --------------------------------------------------
    // `route`: "important" or "activity" (a notification), "feed" (a published
    // object) or "log"; `action` the verb of an important one ("" none).
    function emitEvent(name, route, data, title, body, level, tag, obj, action) {
        const entry = { name: name, route: route, slot: root.slot, epoch: root.epoch,
                        time: Date.now(), title: title, result: route === "log" ? "" : "…" }
        eventLog.insert(0, entry)
        if (eventLog.count > 60) eventLog.remove(60)
        root.nodeEvent(name, data)
        console.log("node_stub event " + JSON.stringify({ name: name, slot: root.slot,
                                                         epoch: root.epoch, data: data }))
        if (route === "important" || route === "activity") {
            root._posted++
            const n = { title: title, body: body || "", level: level || "info", tag: tag || "" }
            if (route === "important") {
                n.important = true
                if (action) n.action = action
            }
            logos.request("basecamp.notifications.post", n,
                function (res) { setResult(entry.time, res.ok ? "sent" : res.error) })
        } else if (route === "feed") {
            logos.request("basecamp.objects.publish", ({ objects: [obj] }),
                function (res) { setResult(entry.time, res.ok ? "published" : res.error) })
        }
    }
    function setResult(time, text) {
        for (let i = 0; i < eventLog.count; i++)
            if (eventLog.get(i).time === time) { eventLog.setProperty(i, "result", text); return }
    }

    // ---- state changes ---------------------------------------------------------
    function start() {
        if (state_ !== "stopped") return
        state_ = "starting"; _stateTicks = 0; peers = 0
        emitEvent("node.starting", "log", {}, "Node starting")
    }
    function stop() {
        state_ = "stopped"; peers = 0; claiming = false
        emitEvent("node.stopped", "log", {}, "Node stopped")     // the person did it: no news
    }
    function losePeers() {
        if (state_ !== "online" && state_ !== "catching_up") return
        state_ = "offline"; _stateTicks = 0; peers = 0
        emitEvent("node.offline", "important", { height: blockHeight },
                  "Your node lost its peers",
                  "It stopped following the chain at block " + blockHeight + ". It keeps trying to reconnect.",
                  "warning", "node-state", undefined, qsTr("Open"))
    }
    function goOnline(wasOffline) {
        state_ = "online"; _stateTicks = 0
        emitEvent("node.online", "important", { height: blockHeight, peers: peers },
                  wasOffline ? "Your node is back online" : "Your node is online",
                  "Following the chain at block " + blockHeight + " with " + peers + " peers.",
                  "success", "node-state")
    }
    function newEpoch() {
        epoch += 1
        const opened = pendingVouchers
        claimableVouchers += pendingVouchers
        pendingVouchers = 0
        autoClaimAtSlot = autoClaimLeader ? epoch * slotsPerEpoch + 20 + Math.floor(Math.random() * (slotsPerEpoch / 2))
                                          : -1
        emitEvent("epoch.started", "feed", { epoch: epoch, vouchersOpened: opened },
                  "Epoch " + epoch + " started", "", "", "",
                  { key: "epoch-" + epoch, type: "x.node_stub.epoch", title: "Epoch " + epoch + " started",
                    subtitle: opened > 0 ? opened + " leader reward" + (opened > 1 ? "s" : "") + " became claimable"
                                         : "Slot " + slot, time: Date.now() })
        if (claimableVouchers > 0 && !autoClaimLeader)
            emitEvent("vouchers.claimable", "important", { count: claimableVouchers },
                      claimableVouchers + " leader reward" + (claimableVouchers > 1 ? "s" : "") + " ready to claim",
                      "About " + lgo(claimableVouchers * (voucherReward - claimFee)) + " after fees.",
                      "info", "vouchers", undefined, qsTr("Claim"))
    }
    function proposeBlock() {
        blocksProposed += 1
        pendingVouchers += 1
        emitEvent("block.proposed", "feed", { height: blockHeight },
                  "You proposed block " + blockHeight, "", "", "",
                  { key: "block-" + blockHeight, type: "x.node_stub.block", title: "You proposed block " + blockHeight,
                    subtitle: "Its reward is claimable from epoch " + (epoch + 1), time: Date.now() })
    }
    function claim(auto) {
        if (claiming || claimableVouchers <= 0 || state_ !== "online") return
        claiming = true
        claimTimer.auto = auto
        claimTimer.count = claimableVouchers
        claimTimer.restart()
        emitEvent("vouchers.claim_sent", "log", { count: claimableVouchers, auto: auto },
                  (auto ? "Auto-claim sent for " : "Claim sent for ") + claimableVouchers + " voucher(s)")
    }
    Timer {
        id: claimTimer
        property bool auto: false
        property int count: 0
        interval: 3000 / root.speed
        onTriggered: {
            root.claiming = false
            if (root.state_ !== "online") {
                root.emitEvent("vouchers.claim_failed", "important", { count: count },
                               "A leader reward claim did not land",
                               "Your node went offline before it settled. The rewards are still claimable.",
                               "warning", "vouchers", undefined, qsTr("Retry"))
                return
            }
            const net = count * (root.voucherReward - root.claimFee)
            root.claimableVouchers -= count
            root.balance += net
            // Auto-claim happened while the person was elsewhere: important. A
            // claim they made here, in front of them: activity. Either way the
            // same tag resolves "ready to claim".
            root.emitEvent("vouchers.claimed", auto ? "important" : "activity", { count: count, net: net, auto: auto },
                           "Claimed " + count + " leader reward" + (count > 1 ? "s" : ""),
                           "+" + root.lgo(net) + " after fees" + (auto ? ", by auto-claim." : "."),
                           "success", "vouchers")
        }
    }

    // ---- the clock -------------------------------------------------------------
    Timer {
        interval: 250; repeat: true; running: true
        onTriggered: {
            root.slot += root.speed                       // the chain moves whatever we do
            if (root.slot % root.slotsPerBlock < root.speed) root.tipHeight += 1
            if (root.slot % root.slotsPerEpoch < root.speed && root.state_ === "online") root.newEpoch()
            else if (root.slot % root.slotsPerEpoch < root.speed) root.epoch += 1
            root._stateTicks += 1
            switch (root.state_) {
            case "starting":
                if (root._stateTicks >= 8) {
                    root.state_ = "catching_up"; root._stateTicks = 0; root.peers = 6
                    root.blockHeight = Math.max(0, root.tipHeight - 120)
                    root.emitEvent("node.catching_up", "log", { from: root.blockHeight, to: root.tipHeight },
                                   "Catching up from block " + root.blockHeight)
                }
                break
            case "catching_up":
                root.blockHeight = Math.min(root.tipHeight, root.blockHeight + 6 * root.speed)
                root.peers = Math.min(12, root.peers + (Math.random() < 0.2 ? 1 : 0))
                if (root.blockHeight >= root.tipHeight) root.goOnline(catchUp.wasOffline)
                break
            case "offline":
                if (root._stateTicks >= 32 / root.speed) {
                    root.state_ = "catching_up"; root._stateTicks = 0; root.peers = 3
                    catchUp.wasOffline = true
                    root.emitEvent("node.reconnected", "log", { peers: 3 }, "Found peers again")
                }
                break
            case "online":
                catchUp.wasOffline = false
                if (root.blockHeight < root.tipHeight) {
                    root.blockHeight = root.tipHeight
                    if (Math.random() < root.leaderChance) root.proposeBlock()
                }
                if (root.slot % root.powEverySlots < root.speed) {
                    root.balance += root.powReward
                    root.emitEvent("pow.claimed", "feed", { amount: root.powReward },
                                   "Mining reward claimed", "", "", "",
                                   { key: "pow-" + root.slot, type: "x.node_stub.mining",
                                     title: "Mining reward claimed: +" + root.lgo(root.powReward),
                                     subtitle: "Auto-claim, block " + root.blockHeight, time: Date.now() })
                }
                if (root.autoClaimAtSlot >= 0 && root.slot >= root.autoClaimAtSlot) {
                    root.autoClaimAtSlot = -1
                    root.claim(true)
                }
                break
            }
        }
    }
    QtObject { id: catchUp; property bool wasOffline: false }

    // ---- the page --------------------------------------------------------------
    // Width classes as the design system defines them (phone < 600 <= tablet < 840 <= desktop),
    // computed here: the 0.4.1 Theme this app's engine gets has no windowClass() yet.
    readonly property string cls: width < 600 ? "phone" : width < 840 ? "tablet" : "desktop"
    readonly property int margin: cls === "phone" ? Theme.spacing.large : cls === "tablet" ? Theme.spacing.xlarge : Theme.spacing.xxlarge

    ListModel { id: eventLog }

    Flickable {
        id: page
        objectName: "nodeStubScroll"
        anchors.fill: parent
        contentHeight: col.implicitHeight + 2 * root.margin
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: col
            x: root.margin + Math.max(0, (page.width - 2 * root.margin - 1200) / 2)
            y: root.margin
            width: Math.min(1200, page.width - 2 * root.margin)
            spacing: Theme.spacing.large

            // header: name, state, start/stop
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.medium
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing.tiny
                    LogosText {
                        Layout.fillWidth: true
                        text: "Node (demo)"
                        font.pixelSize: Theme.typography.panelTitleText
                        font.weight: Theme.typography.weightBold
                        color: Theme.palette.text
                        elide: Text.ElideRight
                    }
                    RowLayout {
                        spacing: Theme.spacing.small
                        Rectangle { width: 10; height: 10; radius: 5; color: root.stateColor }
                        LogosText {
                            objectName: "nodeStubState"
                            text: root.stateLabel + (root.state_ === "stopped" ? ""
                                  : " · " + root.peers + " peers · block " + root.blockHeight)
                            color: Theme.palette.textSecondary
                            font.pixelSize: Theme.typography.secondaryText
                        }
                    }
                }
                LogosButton {
                    objectName: "nodeStubStartStop"
                    text: root.state_ === "stopped" ? "Start node" : "Stop"
                    variant: root.state_ === "stopped" ? LogosButton.Variant.Primary : LogosButton.Variant.Secondary
                    onClicked: root.state_ === "stopped" ? root.start() : root.stop()
                }
            }

            LogosText {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.palette.textTertiary
                font.pixelSize: Theme.typography.secondaryText
                text: "A simulated node for demos: one epoch is " + root.slotsPerEpoch + " slots ("
                      + Math.round(root.slotsPerEpoch / 4 / root.speed) + " s here). It reports what a real node would: "
                      + "going online or offline, rewards to claim and claims that fail are important (a toast, a dot, "
                      + "on top of Activity); epochs, blocks you proposed and mining rewards go to the feed. "
                      + "Switch to another tab to see the dot: what arrives while you look at this one is seen."
            }

            // epoch progress
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.tiny
                RowLayout {
                    Layout.fillWidth: true
                    LogosText { text: "Epoch " + root.epoch; color: Theme.palette.text; font.weight: Theme.typography.weightMedium }
                    Item { Layout.fillWidth: true }
                    LogosText {
                        text: "slot " + root.epochSlot + " of " + root.slotsPerEpoch
                        color: Theme.palette.textSecondary
                        font.pixelSize: Theme.typography.secondaryText
                    }
                }
                LogosProgressBar {
                    Layout.fillWidth: true
                    from: 0; to: root.slotsPerEpoch; value: root.epochSlot
                }
            }

            // stat cards: 4 across, 2x2, 1 (never 3+1)
            GridLayout {
                Layout.fillWidth: true
                columns: root.cls === "desktop" ? 4 : root.cls === "tablet" ? 2 : 1
                columnSpacing: Theme.spacing.medium
                rowSpacing: Theme.spacing.medium
                LogosStatCard { Layout.fillWidth: true; label: "Balance"; value: root.lgo(root.balance) }
                LogosStatCard {
                    Layout.fillWidth: true; label: "Leader rewards"
                    value: root.claimableVouchers + " to claim"
                    caption: root.pendingVouchers > 0 ? root.pendingVouchers + " more next epoch" : "From blocks you proposed"
                }
                LogosStatCard { Layout.fillWidth: true; label: "Blocks proposed"; value: String(root.blocksProposed); caption: "This session" }
                LogosStatCard { Layout.fillWidth: true; label: "Mining"; value: root.state_ === "online" ? "On" : "Paused"; caption: "Rewards auto-claimed" }
            }

            // leader rewards
            LogosGroupBox {
                Layout.fillWidth: true
                title: "Leader rewards"
                ColumnLayout {
                    anchors.left: parent.left; anchors.right: parent.right
                    spacing: Theme.spacing.medium
                    LogosText {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Theme.palette.textSecondary
                        text: root.claimableVouchers > 0
                              ? root.claimableVouchers + " voucher(s), about " + root.lgo(root.claimableVouchers * (root.voucherReward - root.claimFee))
                                + " after a " + root.lgo(root.claimFee) + " fee each."
                              : "Nothing to claim. A block you propose becomes a voucher you can claim from the next epoch."
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacing.medium
                        LogosSwitch {
                            objectName: "nodeStubAutoClaim"
                            implicitHeight: 44   // touch target; the 0.4.1 switch is 36
                            checked: root.autoClaimLeader
                            onToggled: {
                                root.autoClaimLeader = checked
                                root.autoClaimAtSlot = checked ? root.slot + 20 + Math.floor(Math.random() * (root.slotsPerEpoch - root.epochSlot) / 2) : -1
                            }
                        }
                        LogosText {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: Theme.palette.text
                            text: "Claim automatically, at a random time in each epoch"
                        }
                    }
                    LogosButton {
                        objectName: "nodeStubClaim"
                        Layout.fillWidth: root.cls === "phone"
                        text: root.claiming ? "Claiming…" : "Claim now"
                        variant: LogosButton.Variant.Primary
                        enabled: !root.claiming && root.claimableVouchers > 0 && root.state_ === "online"
                        onClicked: root.claim(false)
                    }
                }
            }

            // demo controls
            LogosGroupBox {
                Layout.fillWidth: true
                title: "Demo controls"
                Flow {
                    anchors.left: parent.left; anchors.right: parent.right
                    spacing: Theme.spacing.small
                    LogosButton { objectName: "nodeStubWin"; text: "Win a block"
                        enabled: root.state_ === "online"; onClicked: { root.blockHeight += 1; root.tipHeight = Math.max(root.tipHeight, root.blockHeight); root.proposeBlock() } }
                    LogosButton { objectName: "nodeStubNextEpoch"; text: "Next epoch now"
                        enabled: root.state_ === "online"
                        onClicked: { root.slot = (root.epoch + 1) * root.slotsPerEpoch - 1 } }
                    LogosButton { objectName: "nodeStubLosePeers"; text: "Lose peers"
                        enabled: root.state_ === "online" || root.state_ === "catching_up"; onClicked: root.losePeers() }
                    LogosButton { objectName: "nodeStubSpeed"; text: "Speed: " + root.speed + "×"
                        onClicked: root.speed = root.speed === 1 ? 4 : 1 }
                }
            }

            // event log
            LogosText {
                text: "Events"
                color: Theme.palette.text
                font.pixelSize: Theme.typography.subtitleText
                font.weight: Theme.typography.weightMedium
            }
            LogosText {
                visible: eventLog.count === 0
                text: "Start the node to see events."
                color: Theme.palette.textTertiary
            }
            Repeater {
                model: eventLog
                delegate: RowLayout {
                    required property string name
                    required property string route
                    required property string title
                    required property string result
                    required property int slot
                    Layout.fillWidth: true
                    spacing: Theme.spacing.small
                    LogosBadge {
                        text: route === "important" ? "Important" : route === "activity" ? "Activity"
                            : route === "feed" ? "Feed" : "Log"
                        color: route === "important" ? Theme.palette.accentOrange
                             : route === "activity" || route === "feed" ? Theme.palette.info : Theme.palette.textTertiary
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        LogosText { Layout.fillWidth: true; text: title; color: Theme.palette.text; elide: Text.ElideRight }
                        LogosText {
                            Layout.fillWidth: true
                            text: name + " · slot " + slot + (result ? " · " + result : "")
                            color: Theme.palette.textTertiary
                            font.pixelSize: Theme.typography.secondaryText
                            font.family: Theme.typography.mono
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }
}
