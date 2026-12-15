.pragma library

// Home's feed and the Activity panel (docs/experiments/OBJECTS.md "Feed"):
// pure functions over the rows the host builds (backend.homeFeed, app/HomeFeed)
// and the shell's Activity entries. Tested in tests/qml/tst_Feed.qml.

.import "SearchHighlight.js" as Highlight

function str(v) { return typeof v === "string" ? v : "" }

// `template`'s %1..%9 filled in one pass (a chained arg() would fill a value
// that reads "%2" again).
function fill(template, values) {
    return String(template).replace(/%([1-9])/g, function (m, n) { return n <= values.length ? String(values[n - 1]) : m })
}

function arr(v) {
    if (Array.isArray(v)) return v
    if (v !== null && typeof v === "object" && typeof v.length === "number")
        return Array.prototype.slice.call(v)
    return []
}

// Names an app can't be shown as on its own: the host's, and the shell's own
// apps beside it. Compared trimmed, case-insensitively.
var kReserved = ["basecamp", "logos basecamp", "applications", "package manager", "settings"]

// Who a row came from, as the person reads it: the installed app's display
// name, from Basecamp's list (`apps`, launcherApps), never the app's text.
// When that name is one the host uses, or another installed app's, the module
// name follows in brackets, so no app passes as Basecamp or as another app.
// An app not installed (a core module) shows its module name.
//   -> { label, icon, fullBleed }
function sourceOf(app, apps, senderName) {
    app = str(app)
    apps = arr(apps)
    var me = null
    for (var i = 0; i < apps.length; ++i)
        if (apps[i] && apps[i].name === app) { me = apps[i]; break }
    // Not an app: a core module, by the display_name the host read from its
    // metadata (`senderName`), with the same guard against passing as another.
    if (!me) {
        var given = str(senderName).trim()
        if (given.length === 0) return { label: app, icon: "", fullBleed: false }
        var low = given.toLowerCase()
        var taken = kReserved.indexOf(low) >= 0
        for (var k = 0; k < apps.length && !taken; ++k)
            if (apps[k] && str(apps[k].displayName).trim().toLowerCase() === low) taken = true
        return { label: taken ? given + " (" + app + ")" : given, icon: "", fullBleed: false }
    }
    var name = str(me.displayName).trim()
    if (name.length === 0) return { label: app, icon: str(me.iconPath), fullBleed: me.supportsFullBleedIcon === true }
    var lower = name.toLowerCase()
    var clash = kReserved.indexOf(lower) >= 0
    for (var j = 0; j < apps.length && !clash; ++j)
        if (apps[j] && apps[j].name !== app && str(apps[j].displayName).trim().toLowerCase() === lower) clash = true
    return { label: clash ? name + " (" + app + ")" : name,
             icon: str(me.iconPath), fullBleed: me.supportsFullBleedIcon === true }
}

// What this visit shows as new: `newIds` (row id -> true) plus the rows still
// unseen. Kept for the whole visit, so a row keeps its dot after the view
// marks it seen. Returns { map, added }: `added` the store ids (`ref`) of
// objects newly in the map, for the view to mark seen; `map` is `newIds`
// itself when nothing was added. Notifications are seen on top of Activity.
function addUnseen(newIds, rows) {
    rows = arr(rows)
    var added = [], addedIds = []
    for (var i = 0; i < rows.length; ++i) {
        var r = rows[i]
        if (!r || r.unseen !== true || str(r.id).length === 0) continue
        if (newIds[r.id] === true || addedIds.indexOf(r.id) >= 0) continue
        addedIds.push(r.id)
        if (r.source === "object") added.push(str(r.ref))
    }
    if (addedIds.length === 0) return { map: newIds, added: added }
    var map = Object.assign({}, newIds)
    for (var j = 0; j < addedIds.length; ++j) map[addedIds[j]] = true
    return { map: map, added: added }
}

// Basecamp's own events (ActivityLog.entries: { kind, time, app, title,
// detail }) as feed rows, source "basecamp". `app` is the app the event is
// about, never who wrote it: only Basecamp writes these.
function hostRows(entries) {
    entries = arr(entries)
    var out = []
    for (var i = 0; i < entries.length; ++i) {
        var e = entries[i]
        if (!e) continue
        out.push({ id: "b:" + i + ":" + (e.time || 0), source: "basecamp", ref: "", app: str(e.app),
                   type: "basecamp", title: str(e.title), subtitle: str(e.detail), icon: "",
                   iconFullBleed: false, time: typeof e.time === "number" ? e.time : 0,
                   unseen: false, level: e.kind === "error" ? "error" : "" })
    }
    return out
}

// Activity's top: the pinned notifications apps posted
// (NotificationCenter.items: { id, app, title, body, level, icon, time,
// important, action, read, open, pinned }), newest first as the host keeps
// them, as rows of the feed's shape (app/HomeFeed rowForNotification) plus
// `action`. `unseen`: its dot. The rest are the host feed's rows.
function pinned(items) {
    items = arr(items)
    var out = []
    for (var i = 0; i < items.length; ++i) {
        var n = items[i]
        if (!n || n.pinned !== true || str(n.id).length === 0 || str(n.app).length === 0) continue
        out.push({ id: "n:" + n.id, source: "notification", ref: str(n.id), app: str(n.app),
                   type: "notification", title: str(n.title), subtitle: str(n.body), icon: str(n.icon),
                   iconFullBleed: false, time: typeof n.time === "number" ? n.time : 0,
                   unseen: n.read !== true, level: str(n.level), action: str(n.action),
                   senderName: str(n.senderName) })
    }
    return out
}

// App rows and Basecamp's rows in one list, newest first; ties keep apps first.
function merge(appRows, basecampRows) {
    var all = arr(appRows).concat(arr(basecampRows))
    var order = all.map(function (r, i) { return { r: r, i: i } })
    order.sort(function (a, b) { return (b.r.time || 0) - (a.r.time || 0) || a.i - b.i })
    return order.map(function (p) { return p.r })
}

// The filter pills for `rows`: "basecamp" when Basecamp has rows, then one
// per type apps used, most first, ties by name: [{ id, count }].
function pills(rows) {
    rows = arr(rows)
    var counts = {}, host = 0
    for (var i = 0; i < rows.length; ++i) {
        if (rows[i].source === "basecamp") { ++host; continue }
        var t = str(rows[i].type)
        counts[t] = (counts[t] || 0) + 1
    }
    var out = Object.keys(counts).map(function (t) { return { id: t, count: counts[t] } })
    out.sort(function (a, b) { return b.count - a.count || (a.id < b.id ? -1 : a.id > b.id ? 1 : 0) })
    if (host > 0) out.unshift({ id: "basecamp", count: host })
    return out
}

// The rows a pill and a query leave: `pill` "" (all), "basecamp" or a type;
// every query word starts a word of the title, the subtitle or `sourceLabel`
// (row -> its app's name), the search's own rule.
function filter(rows, pill, query, sourceLabel) {
    rows = arr(rows)
    var toks = Highlight.tokens(str(query))
    return rows.filter(function (r) {
        if (pill === "basecamp" && r.source !== "basecamp") return false
        if (pill && pill !== "basecamp" && (r.source === "basecamp" || r.type !== pill)) return false
        if (toks.length === 0) return true
        var words = Highlight.tokens(str(r.title) + " " + str(r.subtitle) + " "
                                     + (sourceLabel ? str(sourceLabel(r)) : ""))
        return toks.every(function (t) { return words.some(function (w) { return w.indexOf(t) === 0 }) })
    })
}

// One step of a visit: addUnseen, then `markSeen(refs)` for the objects it
// added (the store forgets they are new; the view keeps the dot until the
// visit ends). Returns the map to keep.
function visit(newIds, rows, markSeen) {
    var r = addUnseen(newIds, rows)
    if (r.added.length > 0 && typeof markSeen === "function") markSeen(r.added)
    return r.map
}

// A tag's name (a pill, an Activity widget): "important", "basecamp" or a
// type, the plural of a known one or an app's own type's last part.
function tagText(id) {
    id = str(id)
    if (id === "important") return qsTr("Important")
    if (id === "basecamp") return qsTr("Basecamp")
    var names = { account: qsTr("Accounts"), asset: qsTr("Assets"), transaction: qsTr("Transactions"),
                  message: qsTr("Messages"), post: qsTr("Posts"), community: qsTr("Communities"),
                  contact: qsTr("Contacts"), news: qsTr("News"), notification: qsTr("Notifications") }
    var parts = id.split(".")
    var t = names[id] || parts[parts.length - 1]
    return t.charAt(0).toUpperCase() + t.slice(1)
}
