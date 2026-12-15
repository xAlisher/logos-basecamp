pragma ComponentBehavior: Bound

import QtQuick

import Logos.Theme

// The one place toasts appear, over the page: bottom right (up to three,
// newest on top, so the older ones stay where they were), clear of the
// controls apps put at their top right; or one at a time above the one bar at
// phone width.
// What apps post (important ones only; published objects never toast: only
// NotificationCenter.posted makes one), and Basecamp's own notices (an intent
// answered by a remembered app, a refused request, a link that failed), shown
// as Basecamp's.
// Its own translucent view, sized to this item (MainContainer::placeToasts);
// never zero tall, or the view stops laying out the next toast.
// Data in: `center` (the host's NotificationCenter, the view's `notifications`)
// and `apps` (backend.launcherApps, for senders' names and icons).
Item {
    id: root
    objectName: "notificationToasts"

    property QtObject center: typeof notifications !== "undefined" ? notifications : null
    property var apps: typeof backend !== "undefined" && backend ? backend.launcherApps || [] : []

    // Set by the shell.
    property bool compact: false
    property int availableWidth: 1000
    // The current tab's app: its calm toasts are not shown (it is in front).
    property string currentApp: ""
    // The Activity panel is open: it shows what is important, no toasts on top of it.
    property bool panelOpen: false
    // Activity's mute (ShellPrefs.toastsMuted): no toasts at all.
    property bool muted: typeof shellPrefs !== "undefined" && shellPrefs ? shellPrefs.toastsMuted : false

    readonly property int cardWidth: compact ? Math.max(200, availableWidth - Theme.spacing.large * 2) : 360
    readonly property int maxToasts: compact ? 1 : 3
    readonly property int count: toasts.count

    width: cardWidth
    height: Math.max(1, column.implicitHeight)

    onPanelOpenChanged: if (panelOpen) toasts.clear()
    onMutedChanged: if (muted) toasts.clear()
    onMaxToastsChanged: {
        while (toasts.count > maxToasts) toasts.remove(toasts.count - 1)
    }

    function appOf(name) {
        for (const a of root.apps) if (a.name === name) return a
        return {}
    }
    function removeId(id) {
        for (let i = 0; i < toasts.count; ++i)
            if (toasts.get(i).nid === id) { toasts.remove(i); return }
    }

    // One toast in. Same app + tag replaces the earlier one; on a phone's one
    // slot a calm toast doesn't push out a warning.
    function add(t) {
        if (root.panelOpen || root.muted) return
        const calm = t.level === "info" || t.level === "success"
        for (let i = 0; i < toasts.count; ++i) {
            const o = toasts.get(i)
            if (t.tag !== "" && o.app === t.app && o.tag === t.tag) { toasts.remove(i); break }
        }
        if (root.compact && calm && toasts.count >= root.maxToasts) {
            const last = toasts.get(toasts.count - 1)
            if (last.level === "warning" || last.level === "error") return
        }
        toasts.insert(0, t)
        while (toasts.count > root.maxToasts) toasts.remove(toasts.count - 1)
    }

    // Basecamp's own notice: app "", not in the notification list. `action`
    // names what its button does (see `act`).
    property int shellSeq: 0
    function notice(tag, level, title, body, actionText, action) {
        root.add({ nid: "basecamp:" + (++root.shellSeq), app: "", tag: tag, level: level,
                   title: title, body: body, icon: "", actionText: actionText || "",
                   action: JSON.stringify(action || null), senderLabel: "" })
    }
    function act(t) {
        const a = JSON.parse(t.action || "null")
        if (a && a.kind === "intentRule" && root.host)
            root.host.showIntentRule(a.intent, a.requester)
        root.removeId(t.nid)
    }

    // A name that reads "%2" stays as it is: one pass, not chained arg().
    function fill(template, values) {
        return template.replace(/%([1-9])/g, (m, n) => n <= values.length ? values[n - 1] : m)
    }

    property QtObject host: typeof backend !== "undefined" ? backend : null

    ListModel { id: toasts }

    Connections {
        target: root.host
        ignoreUnknownSignals: true
        // A remembered choice answered a request without the chooser (#612):
        // said every time, an app switch without a click needs saying.
        function onIntentSwitched(providerLabel, intent, requesterLabel) {
            root.notice("intent", "info", qsTr("Switching to %1").arg(providerLabel),
                        root.fill(qsTr("To answer %1 for %2. Change this in Settings › Intents."),
                                  [intent, requesterLabel]))
        }
        // A block refused a request, once per app and intent a session (the
        // backend's count); later ones show in History alone.
        function onIntentBlocked(requesterLabel, intent, requester) {
            root.notice("intent", "info", qsTr("Blocked"),
                        root.fill(qsTr("%1 asked to %2."), [requesterLabel, intent]),
                        qsTr("Manage"), { kind: "intentRule", intent: intent, requester: requester })
        }
        function onLinkFailed(reason) {
            root.notice("link", "error", qsTr("Link could not be opened"), reason)
        }
    }

    Connections {
        target: root.center
        function onPosted(n) {
            const calm = n.level === "info" || n.level === "success"
            if (calm && n.app === root.currentApp) return
            root.add({ nid: n.id, app: n.app, tag: n.tag, level: n.level, title: n.title,
                       body: n.body, icon: n.icon || "", actionText: n.action || "", action: "",
                       senderLabel: n.senderName || "" })
        }
        function onItemsChanged() {
            // Seen or removed: its toast goes with it. Basecamp's own notices
            // aren't in the list and stay.
            const live = {}
            for (const n of root.center.items) if (!n.read) live[n.id] = true
            for (let i = toasts.count - 1; i >= 0; --i) {
                const t = toasts.get(i)
                if (t.app !== "" && !live[t.nid]) toasts.remove(i)
            }
        }
    }

    Column {
        id: column
        width: root.cardWidth
        spacing: Theme.spacing.small

        Repeater {
            model: toasts
            delegate: NotificationCard {
                id: toast
                required property int index
                required property string nid
                required property string app
                required property string level
                required property string title
                required property string body
                required property string icon
                required actionText
                required property string action
                required property string senderLabel
                objectName: "notificationToast." + index
                width: root.cardWidth
                raised: true
                // A toast is what just happened; the same words Activity uses.
                timeText: qsTr("just now")
                notification: ({ id: nid, app: toast.app, level: level, title: title, body: body, icon: icon, read: false,
                                 senderName: toast.senderLabel })
                sender: root.appOf(toast.app)
                // A toast leaves; the notification stays on top of Activity.
                onDismissed: root.removeId(nid)
                // An app's: open the app (its action too: the app does it).
                // Basecamp's own: its action, or nothing but closing.
                onActivated: toast.app !== "" ? root.center.activate(nid) : root.removeId(nid)
                onActionTriggered: toast.app !== "" ? root.center.activateAction(nid)
                                                    : root.act({ nid: nid, action: toast.action })

                // Calm ones go after 6 s (not while pointed at); a warning or
                // an error stays until dismissed.
                Timer {
                    interval: 6000
                    running: (toast.level === "info" || toast.level === "success") && !toast.hovered
                    onTriggered: root.removeId(toast.nid)
                }
            }
        }
    }
}
