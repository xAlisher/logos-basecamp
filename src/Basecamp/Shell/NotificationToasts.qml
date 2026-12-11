pragma ComponentBehavior: Bound

import QtQuick

import Logos.Theme

// Toasts for what apps post (Activity's "needs you" tier; published objects
// never toast: only NotificationCenter.posted makes one), over the page: top right under the tab bar (up to
// three, newest on top), or one at a time above the one bar at phone width.
// Its own translucent view, sized to this item (MainContainer::placeToasts);
// never zero tall, or the view stops laying out the next toast.
// Data in: `center` (the host's NotificationCenter, the view's `notifications`)
// and `apps` (backend.launcherApps, for senders' names and icons).
Item {
    id: root

    property QtObject center: typeof notifications !== "undefined" ? notifications : null
    property var apps: typeof backend !== "undefined" && backend ? backend.launcherApps || [] : []

    // Set by the shell.
    property bool compact: false
    property int availableWidth: 1000
    // The current tab's app: its calm toasts are not shown (it is in front).
    property string currentApp: ""
    // The Activity panel is open: it shows what needs you, no toasts on top of it.
    property bool panelOpen: false

    readonly property int cardWidth: compact ? Math.max(200, availableWidth - Theme.spacing.large * 2) : 360
    readonly property int maxToasts: compact ? 1 : 3
    readonly property int count: toasts.count

    width: cardWidth
    height: Math.max(1, column.implicitHeight)

    onPanelOpenChanged: if (panelOpen) toasts.clear()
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

    ListModel { id: toasts }

    Connections {
        target: root.center
        function onPosted(n) {
            if (root.panelOpen) return
            const calm = n.level === "info" || n.level === "success"
            if (calm && n.app === root.currentApp) return
            for (let i = 0; i < toasts.count; ++i) {
                const t = toasts.get(i)
                if (n.tag !== "" && t.app === n.app && t.tag === n.tag) { toasts.remove(i); break }
            }
            // A phone's one slot: a calm toast doesn't push out a warning.
            if (root.compact && calm && toasts.count >= root.maxToasts) {
                const last = toasts.get(toasts.count - 1)
                if (last.level === "warning" || last.level === "error") return
            }
            toasts.insert(0, { nid: n.id, app: n.app, tag: n.tag, level: n.level,
                               title: n.title, body: n.body, icon: n.icon || "" })
            while (toasts.count > root.maxToasts) toasts.remove(toasts.count - 1)
        }
        function onItemsChanged() {
            // Read or dismissed: it no longer needs you, its toast goes with it.
            const live = {}
            for (const n of root.center.items) if (!n.read) live[n.id] = true
            for (let i = toasts.count - 1; i >= 0; --i)
                if (!live[toasts.get(i).nid]) toasts.remove(i)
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
                objectName: "notificationToast." + index
                width: root.cardWidth
                raised: true
                notification: ({ id: nid, app: toast.app, level: level, title: title, body: body, icon: icon, read: false })
                sender: root.appOf(toast.app)
                // A toast leaves; the notification still needs you in Activity.
                onDismissed: root.removeId(nid)
                onActivated: root.center.activate(nid)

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
