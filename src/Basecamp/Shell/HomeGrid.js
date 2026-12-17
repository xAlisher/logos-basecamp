.pragma library

// Home's widget grid (basecamp-experiments#49-#54), ported from the October
// home (BasecampHomeModules.js) to the 0.4.1 shell: pure functions over a
// layout, so they are tested outside the page (tests/qml/tst_HomeGrid.qml).
// NewTabPage.qml holds the state and saves it; nothing here touches QML.
//
// A widget is one of home's cards (widgets()): Welcome, Recent apps,
// Activity, All apps. Each is an id; what it draws is the page's. Activity took the place
// of three cards (Feed, Notifications and the old Activity) in settings
// version 2; fromSettings migrates a version 1 save (migrateV1).

function str(v) { return typeof v === "string" ? v : "" }

// A list as a JS array (one that came through C++ is a sequence object
// Array.isArray() says no to); anything that is not a list is [].
function arr(v) {
    if (Array.isArray(v)) return v
    if (v !== null && typeof v === "object" && typeof v.length === "number")
        return Array.prototype.slice.call(v)
    return []
}

// Home's widgets in their first order, with the block each starts as.
// `lead`: a widget that, new to a saved layout, goes near the top rather
// than at the end (Activity, home's main content). `top`: one that, new to a
// saved layout, goes above everything, the whole width, the height
// fixedBlock gives it (Welcome: every saved layout gets it once; hidden, it
// stays hidden).
var kWidgets = [
    { id: "welcome",  w: 4, h: 8, top: true },
    { id: "recent",   w: 2, h: 4 },
    { id: "activity", w: 1, h: 16, lead: true },
    { id: "apps",     w: 2, h: 12 },
    { id: "nodes",    w: 1, h: 8 }
]
function widgetIds() { return kWidgets.map(function (w) { return w.id }) }
function isWidget(id) { return widgetIds().indexOf(id) >= 0 || isAddedWidget(id) }

// Widgets home shows only once added from Edit home (saved in `added`),
// each with the block it starts with: Mining and Epoch as tall as their
// content (kMinRows, raised by layoutFor's needRows), Resources two rows.
var kOptionalWidgets = [
    { id: "mining",    w: 1, h: 2 },
    { id: "epoch",     w: 1, h: 2 },
    { id: "resources", w: 1, h: 8 }
]
function optionalWidgetIds() { return kOptionalWidgets.map(function (w) { return w.id }) }
// Added rather than built in: an optional widget, an Activity tag one or an app's.
function isAddedWidget(id) { return optionalWidgetIds().indexOf(str(id)) >= 0 || isTagWidget(id) || isAppWidget(id) }
// The block an added widget starts with; an app's as wide as it may be
// (maxWidth) and as tall as its content (kMinRows, then layoutFor's needRows).
function startBlock(id) {
    if (isAppWidget(id)) return { w: kMaxColumns, h: kMinRows }
    for (var i = 0; i < kOptionalWidgets.length; ++i)
        if (kOptionalWidgets[i].id === id) return kOptionalWidgets[i]
    return kNewBlock
}

// Activity for one tag, added from Edit home: "activity:important" (what is
// important), "activity:basecamp" (Basecamp's own events) or
// "activity:<type>" (one kind of object: transactions, messages, ...).
var kTagPrefix = "activity:"
function isTagWidget(id) { return /^activity:[A-Za-z0-9_.-]{1,64}$/.test(str(id)) }
function tagOf(id) { return isTagWidget(id) ? id.slice(kTagPrefix.length) : "" }
function isActivityWidget(id) { return id === "activity" || isTagWidget(id) }
// A widget an installed app declares (docs/custom-shell/WIDGETS.md):
// "widget:<app>:<widget id>". The app says what it shows; home draws it.
var kAppPrefix = "widget:"
function appWidgetId(app, id) { return kAppPrefix + app + ":" + id }
function isAppWidget(id) { return /^widget:[A-Za-z0-9_.-]{1,64}:[a-z0-9-]{1,32}$/.test(str(id)) }
function appOf(id) { return isAppWidget(id) ? id.split(":")[1] : "" }
function appWidgetOf(id) { return isAppWidget(id) ? id.split(":")[2] : "" }
// The size each app widget was declared with ("third" or "twoThirds"), by id.
// Home sets it from what installed apps declare before it lays the grid out;
// the one piece of state here, as the size is the app's, not the layout's.
var appWidgetSizes = ({})
function setAppWidgetSizes(sizes) { appWidgetSizes = sizes || ({}) }

// A card a third of the grid wide at most: Activity's and Logos Nodes' rows
// stretch too far to read wider.
function isNarrowWidget(id) { return isActivityWidget(id) || id === "nodes" || optionalWidgetIds().indexOf(id) >= 0 }

// The widest a card may be at `columns`: an Activity card a third of the
// grid (wider, its rows stretch too far to read), at least one column.
function maxWidth(id, columns) {
    if (isAppWidget(id))
        return Math.max(1, Math.floor(columns * (appWidgetSizes[id] === "twoThirds" ? 2 : 1) / 3))
    return isNarrowWidget(id) ? Math.max(1, Math.floor(columns / 3)) : columns
}

// A card's y and h count steps, a quarter of a kRowHeight row each (settings
// version 3; version 2 counted whole rows), so a card can be made about as
// tall as its content. A step is (kRowHeight + gap) / kRowSteps px.
var kRowHeight = 140
var kRowSteps = 4
function stepPitch(gap) { return (kRowHeight + gap) / kRowSteps }
// The least a card is from its handles; its content may need more (needRows).
var kMinRows = 2
var kMaxColumns = 4
// A widget shown since the layout was saved.
var kNewBlock = { w: 1, h: 12 }

// Welcome's height for a grid of `columns`: its steps sit side by side from
// two columns on and stack (full-width buttons) on one.
var kWelcomeRows = { 1: 24, 2: 16, 3: 12, 4: 12 }

// The block a widget always has on `columns` ({ x, w, h }), or null when it
// is free to move and resize: Welcome spans the grid at its own height.
function fixedBlock(id, columns) {
    if (id !== "welcome") return null
    return { x: 0, w: columns, h: kWelcomeRows[columns] || kWelcomeRows[kMaxColumns] }
}

// Columns for a grid `width` px wide: under 600 one, then one more every
// 400 px, at most four.
function columnsFor(width) {
    return width >= 1400 ? 4 : width >= 1000 ? 3 : width >= 600 ? 2 : 1
}

function cell(v, fallback) {
    return typeof v === "number" && isFinite(v) ? Math.round(v) : fallback
}

// Lower than any grid home makes (four cards of kMaxRows): a row
// further down is from a broken save, and compact lifts it anyway.
var kMaxY = 1024

// A block clamped to the grid: one column to all of them, kMinRows to
// kMaxRows rows, not past its right edge, above its top or below kMaxY.
function clampBlock(b, columns) {
    var w = Math.max(1, Math.min(maxWidth(str(b.id), columns), cell(b.w, 1)))
    return {
        id: str(b.id),
        x: Math.max(0, Math.min(columns - w, cell(b.x, 0))),
        y: Math.max(0, Math.min(kMaxY, cell(b.y, 0))),
        w: w,
        // From 1: a fitted widget (layoutFor's fitRows) can be one row, or
        // taller than kMaxRows. The handles keep the rest to sizeLimits.
        h: Math.max(1, Math.min(kMaxFitRows, cell(b.h, kMinRows)))
    }
}

function overlaps(a, b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h
}

function fits(placed, b) {
    for (var i = 0; i < placed.length; ++i)
        if (overlaps(placed[i], b)) return false
    return true
}

// The lowest bottom of the cards in `placed` that `b` overlaps: the first
// row it could fit below them. Its own y when it overlaps none.
function below(placed, b) {
    var y = b.y
    for (var i = 0; i < placed.length; ++i)
        if (overlaps(placed[i], b)) y = Math.max(y, placed[i].y + placed[i].h)
    return y
}

// The row `b` rises to from where it is: under the lowest card above it in
// its columns, else the top.
function riseTo(placed, b) {
    var y = 0
    for (var i = 0; i < placed.length; ++i) {
        var p = placed[i]
        if (p.x < b.x + b.w && b.x < p.x + p.w && p.y + p.h <= b.y) y = Math.max(y, p.y + p.h)
    }
    return y
}

// The blocks top to bottom, left to right; ties keep their order.
function readingOrder(blocks) {
    var order = blocks.map(function (b, i) { return { b: b, i: i } })
    order.sort(function (p, q) { return p.b.y - q.b.y || p.b.x - q.b.x || p.i - q.i })
    return order.map(function (p) { return p.b })
}

// `blocks` (moved, clamped) back in the order of `like`'s ids.
function inOrderOf(like, blocks) {
    var byId = {}
    for (var i = 0; i < blocks.length; ++i) byId[blocks[i].id] = blocks[i]
    return like.map(function (b) { return byId[b.id] })
}

// Every card moves up as far as it can without overlapping another, top to
// bottom and left to right. One that overlaps a card already settled moves
// down until it does not, so the result never overlaps.
function compact(layout) {
    var placed = []
    var order = readingOrder(layout.blocks)
    for (var i = 0; i < order.length; ++i) {
        var b = clampBlock(order[i], layout.columns)
        // Down past what it overlaps, a card at a time, then up in one go.
        while (!fits(placed, b)) b.y = below(placed, b)
        b.y = riseTo(placed, b)
        placed.push(b)
    }
    return { columns: layout.columns, blocks: inOrderOf(layout.blocks, placed) }
}

// `holdId` stays where it is; every other card, in reading order, takes the
// highest free place in its own columns, above the held card too, but not
// above the card before it (so the others keep their order). A card dragged
// below its neighbour thus stays there and the neighbour moves up past it
// (#51), where compact alone would lift the dragged card straight back.
function closeUpAround(layout, holdId) {
    var placed = []
    for (var h = 0; h < layout.blocks.length; ++h)
        if (layout.blocks[h].id === holdId) placed.push(clampBlock(layout.blocks[h], layout.columns))
    var order = readingOrder(layout.blocks)
    var top = 0
    for (var i = 0; i < order.length; ++i) {
        if (order[i].id === holdId) continue
        var b = clampBlock(order[i], layout.columns)
        b.y = top
        while (!fits(placed, b)) b.y += 1
        top = b.y
        placed.push(b)
    }
    return { columns: layout.columns, blocks: inOrderOf(layout.blocks, placed) }
}

// Puts `id` at `block` (clamped); the cards it now overlaps are pushed down,
// out of its way and each other's; they close up around it (closeUpAround),
// then everything compacts.
function settle(layout, id, block) {
    var columns = layout.columns
    var moved = null
    for (var i = 0; i < layout.blocks.length; ++i)
        if (layout.blocks[i].id === id) moved = clampBlock(Object.assign({}, layout.blocks[i], block), columns)
    if (!moved) return layout
    var placed = [moved]
    var order = readingOrder(layout.blocks)
    for (var j = 0; j < order.length; ++j) {
        if (order[j].id === id) continue
        var b = clampBlock(order[j], columns)
        while (!fits(placed, b)) b.y += 1
        placed.push(b)
    }
    return compact(closeUpAround({ columns: columns, blocks: inOrderOf(layout.blocks, placed) }, id))
}

// Moves a card to cell (x, y).
function place(layout, id, x, y) {
    return settle(layout, id, { x: x, y: y })
}

// Gives a card `w` x `h` cells, clamped to the grid and kMinRows. Made
// narrower, it pulls the next card in reading order up into the cell freed
// at its top right (#52), so no column is left empty beside it; compact
// alone only lifts cards, never moves them left.
function resize(layout, id, w, h) {
    var out = settle(layout, id, { w: w, h: h })
    var was = blockFor(layout, id), now = blockFor(out, id)
    if (!was || !now || now.w >= was.w) return out
    var free = { id: "", x: now.x + now.w, y: now.y, w: 1, h: 1 }
    if (free.x >= out.columns || !fits(out.blocks, free)) return out
    var order = readingOrder(out.blocks)
    var next = order[order.indexOf(now) + 1]
    if (!next || free.x + next.w > out.columns) return out
    return place(out, next.id, free.x, free.y)
}

// Lays `blocks` out in their order on `columns`: each at the first free cell
// after the one before it (same row further right, or a row below), so the
// reading order holds; widths clamped. `placed` are cards already there.
function flow(blocks, columns, placed) {
    placed = (placed || []).slice()
    var last = readingOrder(placed)
    var cy = last.length > 0 ? last[last.length - 1].y : 0
    var cx = last.length > 0 ? last[last.length - 1].x : -1
    var out = []
    for (var i = 0; i < blocks.length; ++i) {
        var b = clampBlock(blocks[i], columns)
        var found = false
        for (var y = cy; !found; ++y) {
            for (var x = y === cy ? cx + 1 : 0; x + b.w <= columns && !found; ++x) {
                b.x = x
                b.y = y
                found = fits(placed, b)
            }
        }
        placed.push(b)
        out.push(b)
        cy = b.y
        cx = b.x
    }
    return out
}

// The same cards on `columns` when that width has no layout of its own: in
// reading order, widths clamped, each after the one before, compacted.
function fitTo(layout, columns) {
    return compact({ columns: columns, blocks: flow(readingOrder(layout.blocks), columns) })
}

// The first layout for `ids` (shown widgets, in order) on `columns`: each
// widget's starting block, flowed in order and compacted.
function defaultLayout(ids, columns) {
    var blocks = []
    for (var i = 0; i < ids.length; ++i) {
        var start = null
        for (var k = 0; k < kWidgets.length; ++k)
            if (kWidgets[k].id === ids[i]) start = kWidgets[k]
        // An added widget starts with its own block (startBlock).
        if (!start && isAddedWidget(ids[i])) start = startBlock(ids[i])
        if (start) blocks.push({ id: ids[i], x: 0, y: 0, w: start.w, h: start.h })
    }
    return compact({ columns: columns, blocks: flow(blocks, columns) })
}

// A saved layout made safe: blocks clamped, ones for widgets home no longer
// shows (or twice) dropped, overlaps settled. Null when there is none.
function cleanLayout(layout, columns, ids) {
    if (!layout || typeof layout !== "object") return null
    var seen = {}
    var blocks = arr(layout.blocks).filter(function (b) {
        if (!b || ids.indexOf(b.id) < 0 || seen[b.id] === true) return false
        seen[b.id] = true
        return true
    }).map(function (b) { return clampBlock(b, columns) })
    return compact({ columns: columns, blocks: blocks })
}

// The layout home shows at `columns` for the widgets `ids`: the one saved for
// it, else one derived from the widest saved (fitTo), else the first one.
// `saved` maps a column count to a layout. Widgets shown since get a
// kNewBlock at the end (a lead one near the top, a top one above all);
// hidden ones drop out. A fixed widget (fixedBlock) keeps its shape.
//
// `fitRows(id, w)`, when given, is the rows a widget's content needs at `w`
// columns (0: free to resize): such a widget is always that tall (Recent
// apps one line, All apps every app). `needRows(id)`, when given, is the
// least a free widget's content needs (0: unknown): it is never shorter, so
// nothing is cut, and one saved at kMinRows follows its content.
function layoutFor(saved, columns, ids, fitRows, needRows) {
    var out = savedOrDefault(saved || {}, columns, ids)
    for (var i = 0; i < out.blocks.length; ++i) {
        var b = out.blocks[i]
        var fixed = fixedBlock(b.id, columns)
        if (fixed && (b.x !== fixed.x || b.w !== fixed.w || b.h !== fixed.h))
            out = settle(out, b.id, fixed)
    }
    if (fitRows) {
        for (var j = 0; j < out.blocks.length; ++j) {
            var f = out.blocks[j]
            var rows = fitRows(f.id, f.w)
            if (rows > 0 && f.h !== rows)
                out = settle(out, f.id, { x: f.x, w: f.w, h: rows })
        }
    }
    if (needRows) {
        for (var n = 0; n < out.blocks.length; ++n) {
            var c = out.blocks[n]
            var need = isFree(c.id, columns, fitRows) ? needRows(c.id) : 0
            if (need > c.h)
                out = settle(out, c.id, { x: c.x, w: c.w, h: need })
        }
    }
    return out
}

// Neither fixed (fixedBlock) nor fitted (fitRows): its height is the person's.
function isFree(id, columns, fitRows) {
    return !fixedBlock(id, columns) && !(fitRows && fitRows(id, 1) > 0)
}

function savedOrDefault(saved, columns, ids) {
    var base = cleanLayout(saved[columns], columns, ids)
    if (!base) {
        var widest = 0
        for (var k in saved)
            if (saved.hasOwnProperty(k) && Number(k) > widest && saved[k] && Number(k) <= kMaxColumns)
                widest = Number(k)
        var from = widest > 0 ? cleanLayout(saved[widest], widest, ids) : null
        if (!from) return defaultLayout(ids, columns)
        base = fitTo(from, columns)
    }
    var has = base.blocks.map(function (b) { return b.id })
    var missing = ids.filter(function (id) { return has.indexOf(id) < 0 })
    var added = missing.filter(function (id) { return !isLead(id) && !isTop(id) })
        .map(function (id) { var s = startBlock(id); return { id: id, x: 0, y: 0, w: s.w, h: s.h } })
    var out = added.length === 0 ? base
        : compact({ columns: columns, blocks: base.blocks.concat(flow(added, columns, base.blocks)) })
    var leads = missing.filter(isLead)
    for (var i = 0; i < leads.length; ++i) out = addLead(out, leads[i])
    var tops = missing.filter(isTop)
    for (var t = 0; t < tops.length; ++t) out = addTop(out, tops[t])
    return out
}

function isTop(id) {
    for (var i = 0; i < kWidgets.length; ++i)
        if (kWidgets[i].id === id) return kWidgets[i].top === true
    return false
}

// `id` (a top widget) added above every card, the whole width; the cards
// move down (settle).
function addTop(layout, id) {
    var f = fixedBlock(id, layout.columns) || { x: 0, w: layout.columns, h: kMinRows }
    var withIt = { columns: layout.columns,
                   blocks: layout.blocks.concat([{ id: id, x: 0, y: kMaxY, w: f.w, h: f.h }]) }
    return settle(withIt, id, { x: 0, y: 0, w: f.w, h: f.h })
}

function isLead(id) {
    for (var i = 0; i < kWidgets.length; ++i)
        if (kWidgets[i].id === id) return kWidgets[i].lead === true
    return false
}

// `id` (a lead widget, its starting block) added to `layout` near the top:
// in the top right corner with two columns or more, else under the first
// card; the cards there move down (settle).
function addLead(layout, id) {
    var start = null
    for (var i = 0; i < kWidgets.length; ++i) if (kWidgets[i].id === id) start = kWidgets[i]
    var w = Math.min(start.w, layout.columns)
    var first = readingOrder(layout.blocks)[0]
    var x = layout.columns > 1 ? layout.columns - w : 0
    var y = layout.columns > 1 || !first ? 0 : first.y + first.h
    // Placed below everything first, so settle only moves it up into place.
    var withIt = { columns: layout.columns,
                   blocks: layout.blocks.concat([{ id: id, x: x, y: kMaxY, w: w, h: start.h }]) }
    return settle(withIt, id, { x: x, y: y, w: w, h: start.h })
}

// How many rows the layout takes.
function rowsOf(layout) {
    var rows = 0
    for (var i = 0; i < layout.blocks.length; ++i)
        rows = Math.max(rows, layout.blocks[i].y + layout.blocks[i].h)
    return rows
}

// The block for `id`, or null.
function blockFor(layout, id) {
    for (var i = 0; i < layout.blocks.length; ++i)
        if (layout.blocks[i].id === id) return layout.blocks[i]
    return null
}

// ── edit mode (basecamp-experiments#51) ─────────────────────────────────

// The cell a card dragged to (`x`, `y`) px (its top left, in the grid)
// lands on: the nearest, in reach of the grid. One column moves it up and
// down only. `pitchX` and `pitchY` are a cell plus the gap.
function dropCell(x, y, pitchX, pitchY, columns, w) {
    if (columns <= 1) return { x: 0, y: Math.max(0, Math.round(y / pitchY)) }
    return {
        x: Math.max(0, Math.min(columns - Math.max(1, w), Math.round(x / pitchX))),
        y: Math.max(0, Math.round(y / pitchY))
    }
}

// How far the page scrolls on one tick while a card is held at `y` px in a
// view `height` tall: up near the top, down near the bottom, faster the
// closer to the edge (at most `maxStep`), 0 elsewhere.
var kScrollEdge = 64
function autoScrollStep(y, height, maxStep) {
    var edge = Math.min(kScrollEdge, height / 4)
    if (edge <= 0) return 0
    if (y < edge) return -Math.ceil(maxStep * Math.min(1, (edge - y) / edge))
    if (y > height - edge) return Math.ceil(maxStep * Math.min(1, (y - (height - edge)) / edge))
    return 0
}

// ── resize (basecamp-experiments#52) ────────────────────────────────────

// A card is at most this many steps tall from its handles (eight rows), and
// never narrower than one item card stays readable (px).
var kMaxRows = 32
// A fitted widget's steps (All apps with every app) go past kMaxRows, to this.
var kMaxFitRows = 160
var kMinCardWidth = 280

// What a card's handles allow, in cells: { minW, maxW, minH, maxH }; a
// fixed widget (fixedBlock) only its own size. Width
// from the narrowest that is kMinCardWidth px wide (or the card's own width
// when it is narrower already) to the grid's right edge; height from what
// its content needs (needRows, at least kMinRows) to kMaxRows.
function sizeLimits(block, columns, columnWidth, gap, fitRows, needRows) {
    var fixed = fixedBlock(block.id, columns)
    if (fixed) return { minW: fixed.w, maxW: fixed.w, minH: fixed.h, maxH: fixed.h }
    var fit = fitRows ? fitRows(block.id, block.w) : 0
    var need = needRows ? Math.min(kMaxRows, needRows(block.id)) : 0
    var needW = Math.max(1, Math.ceil((kMinCardWidth + gap) / (columnWidth + gap)))
    var maxW = Math.max(1, Math.min(maxWidth(block.id, columns), columns - block.x))
    return {
        minW: Math.min(needW, block.w, maxW),
        maxW: maxW,
        minH: fit > 0 ? fit : Math.max(kMinRows, need),
        maxH: fit > 0 ? fit : kMaxRows
    }
}

// The cells a card `w` x `h` px tall snaps to (the nearest), within
// `limits` (sizeLimits). `pitchX` is a column plus the gap, `pitchY` a step.
function snapSize(w, h, pitchX, pitchY, gap, limits) {
    var clamp = function (v, lo, hi) { return Math.max(lo, Math.min(hi, v)) }
    return {
        w: clamp(Math.round((w + gap) / pitchX), limits.minW, limits.maxW),
        h: leastToFit(clamp(Math.round((h + gap) / pitchY), limits.minH, limits.maxH), limits)
    }
}

// A height at the least its handles allow is saved as kMinRows: the card
// then follows its content (layoutFor's needRows), shorter or taller.
function leastToFit(h, limits) {
    return h <= limits.minH && limits.minH < limits.maxH ? kMinRows : h
}

// ── keyboard in edit mode (basecamp-experiments#54) ────────────────────

// An arrow key on a card in edit mode: `id` one step left, right, up or
// down (`dx`, `dy` of -1, 0 or 1). The others close up after each move
// (place), so a card one cell further may land back where it was (below a
// taller neighbour); then it tries the next cell, until the card's place
// changes or it reaches the edge. Up past the card above swaps the two.
// The layout itself when nothing would change.
function keyMove(layout, id, dx, dy) {
    var b = blockFor(layout, id)
    if (!b) return layout
    var steps = dx !== 0 ? layout.columns : rowsOf(layout) + 1
    for (var step = 1; step <= steps; ++step) {
        var x = b.x + dx * step, y = b.y + dy * step
        if (x < 0 || x + b.w > layout.columns || y < 0) break
        var out = place(layout, id, x, y)
        var nb = blockFor(out, id)
        if (nb && (nb.x !== b.x || nb.y !== b.y)) return out
    }
    return layout
}

// Shift and an arrow key: `id` one cell wider or narrower (`dw`), taller
// or shorter (`dh`), within `limits` (sizeLimits). A card at the grid's
// right edge grows to the left instead (a handle cannot, a key can). The
// layout itself when it is at the limit.
function keyResize(layout, id, dw, dh, limits) {
    var b = blockFor(layout, id)
    if (!b) return layout
    var h = leastToFit(Math.max(limits.minH, Math.min(limits.maxH, b.h + dh)), limits)
    if (dw > 0 && b.w + dw > limits.maxW && b.w + dw <= layout.columns)
        return settle(layout, id, { x: layout.columns - (b.w + dw), w: b.w + dw, h: h })
    var w = Math.max(limits.minW, Math.min(limits.maxW, b.w + dw))
    if (w === b.w && h === b.h) return layout
    return resize(layout, id, w, h)
}

// What home saves: the widgets it hides and its layouts, one per column
// count.
var kVersion = 3
// `added`: the added widgets (isAddedWidget) home shows, in the order added.
function settingsOf(hidden, layouts, added) {
    return { version: kVersion, hidden: hidden, layouts: layouts, added: arr(added) }
}

// Version 1 had Feed, Notifications and Activity as three cards; version 2
// has one Activity card for all three. A version 1 save becomes version 2:
// in each layout the first of the three's blocks, by the order below (the
// Feed's, the largest and the one people placed last, else the old
// Activity's, else Notifications'), becomes Activity's and the other two go,
// so the card keeps a place the person chose and is never there twice. It
// is hidden only if all three were (one still shown means the person wanted
// some of it). Anything else in the save passes through for fromSettings.
var kMergedV1 = ["feed", "activity", "notifications"]
function migrateV1(settings) {
    var hidden = arr(settings.hidden)
    var allHidden = kMergedV1.every(function (id) { return hidden.indexOf(id) >= 0 })
    var outHidden = hidden.filter(function (id) { return kMergedV1.indexOf(id) < 0 })
    if (allHidden) outHidden.push("activity")
    var layouts = {}
    var inLayouts = settings.layouts && typeof settings.layouts === "object" ? settings.layouts : {}
    for (var k in inLayouts) {
        if (!inLayouts.hasOwnProperty(k)) continue
        var l = inLayouts[k]
        if (!l || typeof l !== "object") continue
        var blocks = arr(l.blocks).filter(function (b) { return b && typeof b === "object" })
        var keep = null
        for (var m = 0; m < kMergedV1.length && !keep; ++m)
            for (var i = 0; i < blocks.length && !keep; ++i)
                if (blocks[i].id === kMergedV1[m]) keep = blocks[i]
        var out = []
        for (var j = 0; j < blocks.length; ++j) {
            var b = blocks[j]
            if (kMergedV1.indexOf(b.id) < 0) out.push(b)
            else if (b === keep) out.push(Object.assign({}, b, { id: "activity" }))
        }
        layouts[k] = Object.assign({}, l, { blocks: out })
    }
    return { version: 2, hidden: outHidden, layouts: layouts }
}

// Version 2 counted whole rows; version 3 counts steps (kRowSteps a row).
// Each block's y and h are scaled, so the cards keep their size and place.
function migrateV2(settings) {
    var layouts = {}
    var inLayouts = settings.layouts && typeof settings.layouts === "object" ? settings.layouts : {}
    for (var k in inLayouts) {
        if (!inLayouts.hasOwnProperty(k)) continue
        var l = inLayouts[k]
        if (!l || typeof l !== "object") continue
        layouts[k] = Object.assign({}, l, { blocks: arr(l.blocks).map(function (b) {
            if (!b || typeof b !== "object") return b
            var out = Object.assign({}, b)
            if (typeof b.y === "number") out.y = b.y * kRowSteps
            if (typeof b.h === "number") out.h = b.h * kRowSteps
            return out
        }) })
    }
    return Object.assign({}, settings, { version: kVersion, layouts: layouts })
}

// What was saved, made safe: { hidden, layouts }; nothing hidden and no
// layouts when nothing usable was.
function fromSettings(settings) {
    var out = { hidden: [], layouts: {}, added: [] }
    if (settings && typeof settings === "object" && settings.version === 1) settings = migrateV1(settings)
    if (settings && typeof settings === "object" && settings.version === 2) settings = migrateV2(settings)
    if (!settings || typeof settings !== "object" || settings.version !== kVersion) return out
    var hidden = arr(settings.hidden)
    for (var i = 0; i < hidden.length; ++i)
        if (isWidget(hidden[i]) && out.hidden.indexOf(hidden[i]) < 0) out.hidden.push(hidden[i])
    var added = arr(settings.added)
    for (var a = 0; a < added.length; ++a)
        if (isAddedWidget(added[a]) && out.added.indexOf(added[a]) < 0) out.added.push(added[a])
    var layouts = settings.layouts
    if (layouts && typeof layouts === "object")
        for (var c = 1; c <= kMaxColumns; ++c)
            if (layouts[String(c)] && typeof layouts[String(c)] === "object")
                out.layouts[String(c)] = layouts[String(c)]
    return out
}

// Saved text (JSON) to settings; {} when it does not parse.
function parse(text) {
    try { var v = JSON.parse(str(text)); return v && typeof v === "object" ? v : {} }
    catch (e) { return {} }
}
