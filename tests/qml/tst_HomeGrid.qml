import QtQuick
import QtTest

import "../../src/Basecamp/Shell/HomeGrid.js" as HomeGrid

// Home's widget grid (#49-#54): columns by width, the first layout, moving,
// resizing and hiding cards, and what is saved, made safe on reading. Welcome
// (a fixed card on top) has its own tests at the end; the others leave it out.
TestCase {
    name: "HomeGrid"

    function ids(layout) { return layout.blocks.map(b => b.id) }
    function others() { return HomeGrid.widgetIds().filter(id => id !== "welcome") }
    function block(layout, id) { return HomeGrid.blockFor(layout, id) }
    function noOverlaps(layout) {
        for (let i = 0; i < layout.blocks.length; ++i)
            for (let j = i + 1; j < layout.blocks.length; ++j)
                if (HomeGrid.overlaps(layout.blocks[i], layout.blocks[j])) return false
        return true
    }

    function test_columns_follow_the_width() {
        compare(HomeGrid.columnsFor(358), 1)
        compare(HomeGrid.columnsFor(668), 2)
        compare(HomeGrid.columnsFor(1200), 3)
        compare(HomeGrid.columnsFor(1360), 3)
        compare(HomeGrid.columnsFor(2000), 4)
    }

    function test_first_layout_has_every_widget_and_no_overlaps() {
        for (let c = 1; c <= 4; ++c) {
            const l = HomeGrid.layoutFor({}, c, others())
            compare(ids(l).sort(), others().sort())
            verify(noOverlaps(l), "no overlaps at " + c)
            for (const b of l.blocks) verify(b.x + b.w <= c, b.id + " inside " + c + " columns")
        }
        // One column: one card under the other, in order.
        const one = HomeGrid.layoutFor({}, 1, others())
        compare(block(one, "recent").y, 0)
        verify(block(one, "activity").y >= block(one, "recent").h)
    }

    function test_moving_a_card_pushes_the_others_and_keeps_order() {
        const l = HomeGrid.layoutFor({}, 2, others())
        const moved = HomeGrid.place(l, "apps", 0, 0)
        compare(block(moved, "apps").y, 0)
        verify(noOverlaps(moved))
        verify(block(moved, "recent").y >= block(moved, "apps").h)
    }

    function test_keys_move_and_resize_within_limits() {
        const l = HomeGrid.layoutFor({}, 3, others())
        // Activity starts in the right column; left moves it, right does not.
        const f = block(l, "activity")
        compare(f.x + f.w, 3)
        const left = HomeGrid.keyMove(l, "activity", -1, 0)
        verify(block(left, "activity").x !== f.x || block(left, "activity").y !== f.y)
        compare(HomeGrid.keyMove(l, "activity", 1, 0), l)
        const limits = HomeGrid.sizeLimits(f, 3, 380, 12)
        const taller = HomeGrid.keyResize(l, "activity", 0, 1, limits)
        compare(block(taller, "activity").h, f.h + 1)
        // Never shorter than kMinRows.
        let shrunk = l
        for (let i = 0; i < 40; ++i) shrunk = HomeGrid.keyResize(shrunk, "activity", 0, -1, limits)
        compare(block(shrunk, "activity").h, HomeGrid.kMinRows)
        verify(noOverlaps(taller))
    }

    function test_drag_snaps_to_the_nearest_cell() {
        compare(HomeGrid.dropCell(410, 130, 392, 132, 3, 1), { x: 1, y: 1 })
        compare(HomeGrid.dropCell(5000, -40, 392, 132, 3, 2), { x: 1, y: 0 })
        compare(HomeGrid.dropCell(300, 270, 392, 132, 1, 1), { x: 0, y: 2 })
        const lim = { minW: 1, maxW: 3, minH: 2, maxH: 8 }
        compare(HomeGrid.snapSize(780, 380, 392, 132, 12, lim), { w: 2, h: 3 })
        compare(HomeGrid.snapSize(10, 10, 392, 132, 12, lim), { w: 1, h: 2 })
    }

    function test_activity_is_second_and_new_to_a_saved_layout_goes_near_the_top() {
        // A first layout: Activity right after Recent apps, every width.
        for (let c = 1; c <= 4; ++c)
            compare(ids({ blocks: HomeGrid.readingOrder(HomeGrid.layoutFor({}, c, others()).blocks) })[1],
                    "activity", c + " columns")
        // A layout saved before Activity existed gets it at the top right, or
        // under the first card at one column; nothing overlaps.
        const before = others().filter(id => id !== "activity")
        for (let c = 1; c <= 3; ++c) {
            const saved = {}
            saved[String(c)] = HomeGrid.layoutFor({}, c, before)
            const now = HomeGrid.layoutFor(saved, c, others())
            const f = block(now, "activity")
            verify(f !== null, "activity added at " + c)
            verify(noOverlaps(now), "no overlaps at " + c)
            if (c > 1) { compare(f.y, 0); compare(f.x + f.w, c) }
            else compare(ids({ blocks: HomeGrid.readingOrder(now.blocks) })[1], "activity")
        }
        // Hidden, it stays hidden: a widget the person hid is not a new one.
        const hidden = HomeGrid.layoutFor({ "2": HomeGrid.layoutFor({}, 2, before) }, 2, before)
        verify(ids(hidden).indexOf("activity") < 0)
    }

    function test_hidden_widgets_drop_out_and_come_back_at_the_end() {
        const shown = others().filter(id => id !== "recent")
        const l = HomeGrid.layoutFor({}, 2, shown)
        verify(ids(l).indexOf("recent") < 0)
        const saved = { "2": l }
        const back = HomeGrid.layoutFor(saved, 2, others())
        verify(ids(back).indexOf("recent") >= 0)
        const a = block(back, "recent")
        compare(a.w, HomeGrid.kNewBlock.w)
        verify(noOverlaps(back))
    }

    function test_a_width_without_a_layout_derives_one_from_the_widest() {
        const three = HomeGrid.place(HomeGrid.layoutFor({}, 3, others()), "apps", 0, 0)
        const two = HomeGrid.layoutFor({ "3": three }, 2, others())
        compare(two.columns, 2)
        compare(ids({ blocks: HomeGrid.readingOrder(two.blocks) })[0], "apps")
        verify(noOverlaps(two))
    }

    function test_saved_settings_are_made_safe() {
        compare(HomeGrid.fromSettings(null), { hidden: [], layouts: {}, added: [] })
        compare(HomeGrid.fromSettings({ version: 4, hidden: ["apps"] }), { hidden: [], layouts: {}, added: [] })
        compare(HomeGrid.parse(JSON.stringify(HomeGrid.settingsOf([], {}))).version, 3)
        const s = HomeGrid.fromSettings({ version: 1, hidden: ["apps", "apps", "evil", 3],
                                          layouts: { "2": { columns: 2, blocks: [] }, "9": {}, "x": 1 } })
        compare(s.hidden, ["apps"])
        compare(Object.keys(s.layouts), ["2"])
        compare(HomeGrid.parse("{not json"), {})
        compare(HomeGrid.parse(JSON.stringify(HomeGrid.settingsOf(["apps"], {}))).hidden, ["apps"])
        // A broken saved layout is clamped and settled, never trusted.
        const l = HomeGrid.layoutFor({ "2": { columns: 2, blocks: [
            { id: "apps", x: 7, y: -3, w: 9, h: 99 }, { id: "apps", x: 0, y: 0, w: 1, h: 2 },
            { id: "recent", x: 0, y: 0, w: 1, h: 2 }, { id: "nope", x: 0, y: 0, w: 1, h: 2 } ] } },
            2, others())
        const apps = block(l, "apps")
        verify(apps.x + apps.w <= 2)
        verify(apps.h <= HomeGrid.kMaxFitRows)
        verify(ids(l).indexOf("nope") < 0)
        verify(noOverlaps(l))
    }

    // ── Settings version 1: Feed, Notifications and Activity were three cards ──

    function v1(hidden, blocks) {
        return { version: 1, hidden: hidden, layouts: { "2": { columns: 2, blocks: blocks } } }
    }

    function test_v1_feed_block_becomes_activity_once() {
        const s = HomeGrid.fromSettings(v1([], [
            { id: "recent", x: 0, y: 0, w: 1, h: 2 },
            { id: "feed", x: 1, y: 0, w: 1, h: 4 },
            { id: "notifications", x: 0, y: 2, w: 1, h: 2 },
            { id: "activity", x: 0, y: 4, w: 1, h: 3 },
            { id: "apps", x: 0, y: 7, w: 2, h: 3 } ]))
        compare(s.hidden, [])
        const l = HomeGrid.layoutFor(s.layouts, 2, others())
        compare(ids(l).sort(), ["activity", "apps", "nodes", "recent"])
        // Whole rows then, steps now (kRowSteps a row).
        compare(block(l, "activity"), { id: "activity", x: 1, y: 0, w: 1, h: 16 }, "keeps the Feed's place")
        verify(noOverlaps(l))
        // The others close up: no hole where Notifications and Activity were.
        compare(block(l, "apps").y, 16)
    }

    function test_v1_without_a_feed_keeps_the_old_activity_place() {
        // Saved before the Feed existed.
        const s = HomeGrid.fromSettings(v1([], [
            { id: "recent", x: 0, y: 0, w: 2, h: 2 },
            { id: "notifications", x: 0, y: 2, w: 1, h: 2 },
            { id: "activity", x: 1, y: 2, w: 1, h: 3 },
            { id: "apps", x: 0, y: 5, w: 2, h: 3 } ]))
        const l = HomeGrid.layoutFor(s.layouts, 2, others())
        compare(ids(l).filter(id => id === "activity").length, 1, "never twice")
        compare(block(l, "activity").x, 1)
        compare(block(l, "activity").h, 12)
        verify(noOverlaps(l))
        // Only Notifications: its place.
        const n = HomeGrid.fromSettings(v1([], [{ id: "notifications", x: 1, y: 3, w: 1, h: 2 }]))
        compare(n.layouts["2"].blocks, [{ id: "activity", x: 1, y: 12, w: 1, h: 8 }])
    }

    function test_v1_hidden_only_if_all_three_were() {
        compare(HomeGrid.fromSettings(v1(["feed", "notifications", "activity", "apps"], [])).hidden,
                ["apps", "activity"])
        compare(HomeGrid.fromSettings(v1(["notifications", "activity"], [])).hidden, [],
                "the Feed was shown: so is Activity")
        compare(HomeGrid.fromSettings(v1(["notifications"], [])).hidden, [])
    }

    function test_v1_broken_saves_do_not_crash() {
        compare(HomeGrid.fromSettings({ version: 1 }), { hidden: [], layouts: {}, added: [] })
        const s = HomeGrid.fromSettings({ version: 1, hidden: "feed",
                                          layouts: { "2": { blocks: [null, 3, { id: "feed" }] }, "3": null } })
        compare(s.hidden, [])
        const l = HomeGrid.layoutFor(s.layouts, 2, others())
        compare(ids(l).filter(id => id === "activity").length, 1)
        verify(noOverlaps(l))
        // Saved again, it is version 3 and reads back the same.
        const again = HomeGrid.fromSettings(HomeGrid.parse(JSON.stringify(HomeGrid.settingsOf(s.hidden, s.layouts))))
        compare(again, s)
    }

    // ── Settings version 2: heights in whole rows; version 3 counts steps ──

    function test_v2_rows_become_steps_and_look_the_same() {
        const s = HomeGrid.fromSettings({ version: 2, hidden: ["apps"], added: ["mining"], layouts: {
            "3": { columns: 3, blocks: [{ id: "recent", x: 0, y: 0, w: 2, h: 1 },
                                        { id: "nodes", x: 0, y: 1, w: 1, h: 2 },
                                        { id: "mining", x: 1, y: 1, w: 1, h: 2 },
                                        { id: "activity", x: 2, y: 0, w: 1, h: 4 }] } } })
        compare(s.hidden, ["apps"])
        compare(s.added, ["mining"])
        const l = HomeGrid.layoutFor(s.layouts, 3, ["recent", "activity", "nodes", "mining"])
        const r = HomeGrid.kRowSteps
        compare(block(l, "nodes"), { id: "nodes", x: 0, y: r, w: 1, h: 2 * r })
        compare(block(l, "mining"), { id: "mining", x: 1, y: r, w: 1, h: 2 * r })
        compare(block(l, "activity"), { id: "activity", x: 2, y: 0, w: 1, h: 4 * r })
        // The same pixels: a v2 card of h rows was h * (row + gap) - gap tall.
        const gap = 16, pitch = HomeGrid.stepPitch(gap)
        compare(block(l, "nodes").h * pitch - gap, 2 * (HomeGrid.kRowHeight + gap) - gap)
        // Broken blocks pass through to the clamps, not a crash.
        const b = HomeGrid.fromSettings({ version: 2, layouts: { "2": { blocks: [null, { id: "nodes", y: "x" }] } } })
        verify(noOverlaps(HomeGrid.layoutFor(b.layouts, 2, ["nodes"])))
    }

    // ── A card never shorter than its content (needRows) ──

    function test_a_card_is_never_shorter_than_its_content() {
        const need = id => id === "mining" ? 5 : id === "epoch" ? 3 : 0
        const saved = { "3": { columns: 3, blocks: [{ id: "mining", x: 0, y: 0, w: 1, h: 2 },
                                                    { id: "epoch", x: 0, y: 2, w: 1, h: 9 },
                                                    { id: "nodes", x: 1, y: 0, w: 1, h: 8 }] } }
        const l = HomeGrid.layoutFor(saved, 3, ["mining", "epoch", "nodes"], null, need)
        compare(block(l, "mining").h, 5, "raised to its content")
        compare(block(l, "epoch").h, 9, "taller than its content stays so")
        compare(block(l, "epoch").y, 5, "the card under it moves down")
        compare(block(l, "nodes").h, 8, "nothing known, nothing changes")
        verify(noOverlaps(l))
        // The handles stop at the content; a fixed or fitted card ignores it.
        compare(HomeGrid.sizeLimits(block(l, "mining"), 3, 380, 16, null, need).minH, 5)
        compare(HomeGrid.sizeLimits(block(l, "nodes"), 3, 380, 16, null, need).minH, HomeGrid.kMinRows)
        const fit = id => id === "recent" ? 3 : 0
        const r = HomeGrid.layoutFor({}, 3, ["recent"], fit, id => 9)
        compare(block(r, "recent").h, 3)
    }

    function test_shrunk_to_its_content_a_card_follows_it() {
        const need = id => id === "epoch" ? 3 : 0
        const saved = { "3": { columns: 3, blocks: [{ id: "epoch", x: 0, y: 0, w: 1, h: 8 }] } }
        const l = HomeGrid.layoutFor(saved, 3, ["epoch"], null, need)
        const limits = HomeGrid.sizeLimits(block(l, "epoch"), 3, 380, 16, null, need)
        // One step at a time down to the content: saved as kMinRows there.
        let k = l
        for (let i = 0; i < 4; ++i) k = HomeGrid.keyResize(k, "epoch", 0, -1, limits)
        compare(block(k, "epoch").h, 4)
        k = HomeGrid.keyResize(k, "epoch", 0, -1, limits)
        compare(block(k, "epoch").h, HomeGrid.kMinRows)
        // A handle dragged past the content does the same.
        const pitch = HomeGrid.stepPitch(16)
        compare(HomeGrid.snapSize(300, 10, 396, pitch, 16, limits).h, HomeGrid.kMinRows)
        compare(HomeGrid.snapSize(300, 5 * pitch - 16, 396, pitch, 16, limits).h, 5)
        // Then it is as tall as its content, whatever that becomes.
        const shown = { "3": k }
        compare(block(HomeGrid.layoutFor(shown, 3, ["epoch"], null, need), "epoch").h, 3)
        compare(block(HomeGrid.layoutFor(shown, 3, ["epoch"], null, id => 6), "epoch").h, 6)
    }

    // ── Welcome: on top, the whole width, its own height; once ──

    function test_welcome_tops_a_fresh_home() {
        for (let c = 1; c <= 4; ++c) {
            const l = HomeGrid.layoutFor({}, c, HomeGrid.widgetIds())
            compare(block(l, "welcome"), { id: "welcome", x: 0, y: 0, w: c, h: HomeGrid.kWelcomeRows[c] }, c + " columns")
            compare(ids({ blocks: HomeGrid.readingOrder(l.blocks) }).slice(0, 3), ["welcome", "recent", "activity"])
            verify(noOverlaps(l), "no overlaps at " + c)
        }
    }

    function test_welcome_joins_a_saved_layout_on_top_once() {
        for (let c = 1; c <= 4; ++c) {
            const saved = {}
            saved[String(c)] = HomeGrid.layoutFor({}, c, others())
            const now = HomeGrid.layoutFor(saved, c, HomeGrid.widgetIds())
            const w = block(now, "welcome")
            compare(w, { id: "welcome", x: 0, y: 0, w: c, h: HomeGrid.kWelcomeRows[c] }, c + " columns")
            verify(noOverlaps(now))
            // The others keep their places, moved down by Welcome's height.
            for (const b of saved[String(c)].blocks) {
                compare(block(now, b.id).x, b.x)
                compare(block(now, b.id).y, b.y + w.h, b.id + " at " + c)
            }
        }
        // Hidden, it is not shown again: hiding is saved with the layout.
        const s = HomeGrid.fromSettings(HomeGrid.parse(JSON.stringify(
            HomeGrid.settingsOf(["welcome"], { "3": HomeGrid.layoutFor({}, 3, HomeGrid.widgetIds()) }))))
        compare(s.hidden, ["welcome"])
        const shown = HomeGrid.widgetIds().filter(id => s.hidden.indexOf(id) < 0)
        const l = HomeGrid.layoutFor(s.layouts, 3, shown)
        verify(ids(l).indexOf("welcome") < 0)
        compare(ids({ blocks: HomeGrid.readingOrder(l.blocks) })[0], "recent", "the others close up")
    }

    function test_welcome_keeps_its_shape() {
        const saved = { "3": { columns: 3, blocks: [{ id: "recent", x: 0, y: 0, w: 2, h: 2 },
                                                   { id: "welcome", x: 1, y: 2, w: 1, h: 8 }] } }
        const l = HomeGrid.layoutFor(saved, 3, ["welcome", "recent"])
        const w = block(l, "welcome")
        compare([w.x, w.w, w.h], [0, 3, HomeGrid.kWelcomeRows[3]])
        verify(noOverlaps(l))
        const limits = HomeGrid.sizeLimits(w, 3, 380, 12)
        compare(limits, { minW: 3, maxW: 3, minH: w.h, maxH: w.h })
        compare(HomeGrid.keyResize(l, "welcome", 1, 1, limits), l)
        compare(HomeGrid.keyResize(l, "welcome", -1, -1, limits), l)
        compare(HomeGrid.keyMove(l, "welcome", 1, 0), l)
        // Moved down, it may sit lower; never off the left edge.
        const down = HomeGrid.place(l, "welcome", 2, 9)
        compare(block(down, "welcome").x, 0)
        verify(noOverlaps(down))
    }

    function test_fitted_widgets_take_the_rows_their_content_needs() {
        const fit = (id, w) => id === "recent" ? 1 : id === "apps" ? 2 + (4 - w) : 0
        const l = HomeGrid.layoutFor({}, 4, ["recent", "activity", "apps"], fit)
        const r = l.blocks.filter(b => b.id === "recent")[0]
        const a = l.blocks.filter(b => b.id === "apps")[0]
        compare(r.h, 1, "recent: one row")
        compare(a.h, 2 + (4 - a.w), "apps: what its width needs")
        const lim = HomeGrid.sizeLimits(r, 4, 200, 12, fit)
        compare([lim.minH, lim.maxH], [1, 1], "no vertical handle range")
        // Without fitRows nothing changes.
        compare(HomeGrid.sizeLimits(r, 4, 200, 12).minH, HomeGrid.kMinRows)
    }

    function test_tag_widgets_are_saved_added_and_activity_is_a_third_wide() {
        verify(HomeGrid.isWidget("activity:important"))
        verify(HomeGrid.isWidget("activity:x.wallet.balance"))
        verify(!HomeGrid.isWidget("activity:"))
        verify(!HomeGrid.isWidget("activity:<b>"))
        compare(HomeGrid.tagOf("activity:basecamp"), "basecamp")
        const s = HomeGrid.fromSettings(JSON.parse(JSON.stringify(HomeGrid.settingsOf([], {},
            ["activity:important", "activity:important", "nope", "activity:transaction"]))))
        compare(s.added, ["activity:important", "activity:transaction"])
        // An old save has none.
        compare(HomeGrid.fromSettings({ version: 2, hidden: [], layouts: {} }).added, [])
        // Activity cards: at most a third of the grid, never under a column.
        const saved = { "4": { columns: 4, blocks: [{ id: "activity", x: 0, y: 0, w: 4, h: 3 },
                                                    { id: "activity:basecamp", x: 0, y: 3, w: 3, h: 3 }] } }
        const l = HomeGrid.layoutFor(saved, 4, ["activity", "activity:basecamp"])
        compare(block(l, "activity").w, 1)
        compare(block(l, "activity:basecamp").w, 1)
        compare(HomeGrid.sizeLimits(block(l, "activity"), 4, 300, 12).maxW, 1)
        compare(HomeGrid.maxWidth("apps", 4), 4)
        compare(HomeGrid.maxWidth("nodes", 4), 1)
        compare(HomeGrid.maxWidth("nodes", 1), 1)
    }

    function test_optional_widgets_are_added_with_their_own_block() {
        verify(HomeGrid.isAddedWidget("mining"))
        verify(!HomeGrid.isAddedWidget("apps"))
        const s = HomeGrid.fromSettings(JSON.parse(JSON.stringify(HomeGrid.settingsOf([], {}, ["epoch", "nope"]))))
        compare(s.added, ["epoch"])
        const l = HomeGrid.layoutFor({}, 3, ["recent", "epoch"])
        compare(block(l, "epoch").h, 2)
        compare(HomeGrid.maxWidth("resources", 3), 1)
    }

    // Home widgets apps provide (docs/custom-shell/WIDGETS.md): one id per
    // app and widget, added like the optional ones, as wide as declared.
    function test_app_widgets_are_added_and_as_wide_as_declared() {
        const id = HomeGrid.appWidgetId("receiver_ui", "now-playing")
        compare(id, "widget:receiver_ui:now-playing")
        verify(HomeGrid.isAppWidget(id))
        verify(HomeGrid.isAddedWidget(id))
        compare(HomeGrid.appOf(id), "receiver_ui")
        compare(HomeGrid.appWidgetOf(id), "now-playing")
        for (const bad of ["widget:receiver_ui", "widget::x", "widget:a b:x", "widget:a:Now", "widget:a:x:y"])
            verify(!HomeGrid.isAppWidget(bad), bad)
        const s = HomeGrid.fromSettings(JSON.parse(JSON.stringify(HomeGrid.settingsOf([], {}, [id, "widget:a b:x"]))))
        compare(s.added, [id])
        const wide = HomeGrid.appWidgetId("wallet_ui", "balance")
        HomeGrid.setAppWidgetSizes({ [id]: "third", [wide]: "twoThirds" })
        compare(HomeGrid.maxWidth(id, 4), 1)
        compare(HomeGrid.maxWidth(wide, 4), 2)
        compare(HomeGrid.maxWidth(id, 3), 1)
        compare(HomeGrid.maxWidth(wide, 3), 2)
        compare(HomeGrid.maxWidth(wide, 1), 1)
        // New to home: as wide as it may be, as tall as its content (kMinRows, then needRows).
        const l = HomeGrid.layoutFor({}, 3, ["recent", id, wide])
        compare(block(l, id).w, 1)
        compare(block(l, wide).w, 2)
        compare(block(l, id).h, HomeGrid.kMinRows)
        verify(noOverlaps(l))
        HomeGrid.setAppWidgetSizes({})
    }
}
