import QtQuick
import QtTest

import "../../src/Basecamp/Shell/HomeGrid.js" as HomeGrid

// Home's widget grid (#49-#54): columns by width, the first layout, moving,
// resizing and hiding cards, and what is saved, made safe on reading.
TestCase {
    name: "HomeGrid"

    function ids(layout) { return layout.blocks.map(b => b.id) }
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
            const l = HomeGrid.layoutFor({}, c, HomeGrid.widgetIds())
            compare(ids(l).sort(), HomeGrid.widgetIds().sort())
            verify(noOverlaps(l), "no overlaps at " + c)
            for (const b of l.blocks) verify(b.x + b.w <= c, b.id + " inside " + c + " columns")
        }
        // One column: one card under the other, in order.
        const one = HomeGrid.layoutFor({}, 1, HomeGrid.widgetIds())
        compare(block(one, "recent").y, 0)
        verify(block(one, "notifications").y >= 2)
    }

    function test_moving_a_card_pushes_the_others_and_keeps_order() {
        const l = HomeGrid.layoutFor({}, 2, HomeGrid.widgetIds())
        const moved = HomeGrid.place(l, "apps", 0, 0)
        compare(block(moved, "apps").y, 0)
        verify(noOverlaps(moved))
        verify(block(moved, "recent").y >= block(moved, "apps").h)
    }

    function test_keys_move_and_resize_within_limits() {
        const l = HomeGrid.layoutFor({}, 3, HomeGrid.widgetIds())
        const b = block(l, "notifications")
        const left = HomeGrid.keyMove(l, "notifications", -1, 0)
        verify(block(left, "notifications").x !== b.x || block(left, "notifications").y !== b.y)
        // At the right edge it stays.
        compare(HomeGrid.keyMove(l, "notifications", 1, 0), l)
        const limits = HomeGrid.sizeLimits(b, 3, 380, 12)
        const taller = HomeGrid.keyResize(l, "notifications", 0, 1, limits)
        compare(block(taller, "notifications").h, b.h + 1)
        // Never shorter than kMinRows.
        let shrunk = l
        for (let i = 0; i < 10; ++i) shrunk = HomeGrid.keyResize(shrunk, "notifications", 0, -1, limits)
        compare(block(shrunk, "notifications").h, HomeGrid.kMinRows)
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

    function test_hidden_widgets_drop_out_and_come_back_at_the_end() {
        const shown = HomeGrid.widgetIds().filter(id => id !== "activity")
        const l = HomeGrid.layoutFor({}, 2, shown)
        verify(ids(l).indexOf("activity") < 0)
        const saved = { "2": l }
        const back = HomeGrid.layoutFor(saved, 2, HomeGrid.widgetIds())
        verify(ids(back).indexOf("activity") >= 0)
        const a = block(back, "activity")
        compare(a.w, HomeGrid.kNewBlock.w)
        verify(noOverlaps(back))
    }

    function test_a_width_without_a_layout_derives_one_from_the_widest() {
        const three = HomeGrid.place(HomeGrid.layoutFor({}, 3, HomeGrid.widgetIds()), "apps", 0, 0)
        const two = HomeGrid.layoutFor({ "3": three }, 2, HomeGrid.widgetIds())
        compare(two.columns, 2)
        compare(ids({ blocks: HomeGrid.readingOrder(two.blocks) })[0], "apps")
        verify(noOverlaps(two))
    }

    function test_empty_widgets_give_up_their_place_outside_edit_home() {
        const l = HomeGrid.layoutFor({}, 2, HomeGrid.widgetIds())
        const shown = HomeGrid.withoutHidden(l, ["notifications", "activity"])
        compare(ids(shown).sort(), ["apps", "recent"])
        verify(noOverlaps(shown))
        compare(HomeGrid.withoutHidden(l, []), l)
    }

    function test_saved_settings_are_made_safe() {
        compare(HomeGrid.fromSettings(null), { hidden: [], layouts: {} })
        compare(HomeGrid.fromSettings({ version: 2, hidden: ["apps"] }), { hidden: [], layouts: {} })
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
            2, HomeGrid.widgetIds())
        const apps = block(l, "apps")
        verify(apps.x + apps.w <= 2)
        verify(apps.h <= HomeGrid.kMaxRows)
        verify(ids(l).indexOf("nope") < 0)
        verify(noOverlaps(l))
    }
}
