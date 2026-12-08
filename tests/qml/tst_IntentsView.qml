import QtQuick
import QtTest

import Logos.Controls
import Logos.Theme

// Directory import: see tst_IntentChooserDialog.qml.
import "../../src/Basecamp/Settings"

// Settings > Intents (#612): three tabs, Revoke all behind a warning,
// History copied as plain text, blocked rules, and the Directory's rows and
// its filter dropdown.
TestCase {
    id: testCase
    name: "IntentsView"
    when: windowShown
    width: 800
    height: 600

    readonly property var rules: [
        {
            intent: "wallet.send",
            requester: "chat_ui",
            requesterLabel: "Chat",
            provider: "wallet_a",
            providerLabel: "Wallet",
            createdAt: "2026-12-07T10:00:00Z"
        },
        {
            intent: "addressbook.pick",
            requester: "*",
            requesterLabel: "Any app",
            provider: "address_book_ui",
            providerLabel: "Address book",
            createdAt: "2026-12-07T10:05:00Z"
        }
    ]
    readonly property var blockedRule: ({
            intent: "wallet.sign",
            requester: "spam_ui",
            requesterLabel: "Spam",
            provider: "",
            providerLabel: "",
            blocked: true,
            createdAt: "2026-12-08T09:00:00Z"
        })
    readonly property var directory: [
        {
            intent: "wallet.send",
            providers: [
                {
                    label: "Wallet",
                    kind: "app"
                },
                {
                    label: "Signer",
                    kind: "module"
                }
            ],
            users: [
                {
                    label: "Chat",
                    kind: "app"
                }
            ]
        },
        {
            intent: "chain.watch",
            providers: [
                {
                    label: "Watcher",
                    kind: "module"
                }
            ],
            users: []
        },
        {
            intent: "basecamp.settings.open",
            providers: [
                {
                    label: "Basecamp",
                    kind: ""
                }
            ],
            users: [
                {
                    label: "Chat",
                    kind: "app"
                },
                {
                    label: "Web links",
                    kind: ""
                }
            ]
        }
    ]
    readonly property var history: [
        {
            at: "2026-12-07T11:05:00Z",
            intent: "addressbook.pick",
            requesterLabel: "Blockchain",
            providerLabel: "Address book",
            outcome: "remembered"
        },
        {
            at: "2026-12-07T11:00:00Z",
            intent: "wallet.send",
            requesterLabel: "Chat",
            providerLabel: "",
            outcome: "cancelled"
        }
    ]

    Component {
        id: viewComp
        IntentsView {
            width: testCase.width
            height: testCase.height
        }
    }

    Component {
        id: spyComp
        SignalSpy {}
    }

    function makeView(props) {
        const view = createTemporaryObject(viewComp, testCase.Window.window.contentItem, Object.assign({
            rules: testCase.rules,
            directory: testCase.directory,
            history: testCase.history
        }, props || {}));
        verify(view);
        waitForRendering(view);
        return view;
    }

    function test_three_tabs_and_remembered_first() {
        const view = makeView();
        const tabs = findChild(view, "intents.tabs");
        compare(tabs.count, 3);
        compare(tabs.currentIndex, 0);
        verify(findChild(view, "intents.revokeAll").visible, "Remembered choices is the first page");
        verify(!findChild(view, "intents.copyAll").visible, "History is not shown yet");

        tabs.currentIndex = 1;
        waitForRendering(view);
        verify(findChild(view, "intents.directory.copy.wallet.send").visible);

        tabs.currentIndex = 2;
        waitForRendering(view);
        verify(findChild(view, "intents.copyAll").visible);
        verify(findChild(view, "intents.history.copy.1").visible);
    }

    function test_each_tab_has_its_own_empty_state() {
        const view = makeView({
            rules: [],
            directory: [],
            history: []
        });
        verify(!findChild(view, "intents.revokeAll").visible, "no Revoke all when there is nothing to revoke");
        compare(findChild(view, "intents.directory.hint").text, "Nothing installed provides or uses an intent.");
        compare(findChild(view, "intents.history.hint").text, "Nothing asked yet.");
    }

    function test_revoke_all_asks_first_and_cancel_keeps_everything() {
        const view = makeView();
        const spy = createTemporaryObject(spyComp, testCase, {
            target: view,
            signalName: "revokeAllRequested"
        });
        mouseClick(findChild(view, "intents.revokeAll"));
        const dialog = findChild(view, "intents.revokeAllConfirm");
        tryVerify(() => dialog.opened, 3000, "a warning opens");
        verify(findChild(view, "intents.revokeAllConfirm.message").text.indexOf("All 2 remembered") >= 0);
        compare(spy.count, 0, "opening the warning revokes nothing");

        mouseClick(findChild(view, "intents.revokeAllConfirm.cancel"));
        tryVerify(() => !dialog.visible, 3000);
        compare(spy.count, 0, "Cancel keeps the choices");
    }

    function test_revoke_all_confirm_asks_once() {
        const view = makeView();
        const spy = createTemporaryObject(spyComp, testCase, {
            target: view,
            signalName: "revokeAllRequested"
        });
        mouseClick(findChild(view, "intents.revokeAll"));
        const dialog = findChild(view, "intents.revokeAllConfirm");
        tryVerify(() => dialog.opened, 3000);
        mouseClick(findChild(view, "intents.revokeAllConfirm.confirm"));
        tryVerify(() => !dialog.visible, 3000);
        compare(spy.count, 1);
    }

    function test_clear_history_asks_first() {
        const view = makeView();
        findChild(view, "intents.tabs").currentIndex = 2;
        waitForRendering(view);
        const spy = createTemporaryObject(spyComp, testCase, {
            target: view,
            signalName: "clearHistoryRequested"
        });
        mouseClick(findChild(view, "intents.clearHistory"));
        const dialog = findChild(view, "intents.clearHistoryConfirm");
        tryVerify(() => dialog.opened, 3000, "a warning opens");
        verify(findChild(view, "intents.clearHistoryConfirm.message").text.indexOf("All 2 requests") >= 0);
        compare(spy.count, 0, "opening the warning clears nothing");
        mouseClick(findChild(view, "intents.clearHistoryConfirm.cancel"));
        tryVerify(() => !dialog.visible, 3000);
        compare(spy.count, 0, "Cancel keeps the history");

        mouseClick(findChild(view, "intents.clearHistory"));
        tryVerify(() => dialog.opened, 3000);
        mouseClick(findChild(view, "intents.clearHistoryConfirm.confirm"));
        tryVerify(() => !dialog.visible, 3000);
        compare(spy.count, 1, "Clear clears once");
    }

    function test_copy_all_feedback_sits_on_its_button() {
        const view = makeView();
        findChild(view, "intents.tabs").currentIndex = 2;
        waitForRendering(view);
        const writer = findChild(view, "intents.copyAll.writer");
        const button = findChild(view, "intents.copyAll");
        compare(writer.parent, button, "the clipboard writer is laid over Copy all");
        compare(writer.width, button.width);
    }

    function test_history_copies_as_plain_lines() {
        const view = makeView();
        const lines = view.historyText.split("\n");
        compare(lines.length, 2, "one line per request");
        verify(lines[0].indexOf("Blockchain · addressbook.pick · Address book, by a remembered choice") > 0, lines[0]);
        verify(lines[1].indexOf("Chat · wallet.send · Cancelled") > 0, lines[1]);
        compare(findChild(view, "intents.copyAll.writer").value, view.historyText, "Copy all writes exactly that text");
        verify(findChild(view, "intents.history.copy.0").value === lines[0], "a card copies its own line");
    }

    function test_directory_card_copies_its_line() {
        const view = makeView();
        compare(findChild(view, "intents.directory.copy.wallet.send").value, "wallet.send · Answered by Wallet, Signer (background module) · Asked by Chat");
        compare(findChild(view, "intents.directory.copy.basecamp.settings.open").value, "basecamp.settings.open · Answered by Basecamp · Asked by Chat, Web links");
        compare(findChild(view, "intents.directory.copy.chain.watch").value, "chain.watch · Answered by Watcher (background module)", "no Asked by line without a user");
    }

    // Basecamp's own parties by role, as the backend names them; an app that
    // calls itself "Basecamp" is its own name, an app, and not the shell.
    function test_directory_names_basecamp_by_role_and_keeps_an_impostor_apart() {
        const view = makeView({
            directory: [
                {
                    intent: "basecamp.settings.open",
                    providers: [
                        {
                            label: "Basecamp",
                            kind: ""
                        }
                    ],
                    users: [
                        {
                            label: "Basecamp",
                            kind: "app"
                        },
                        {
                            label: "Web links",
                            kind: ""
                        }
                    ]
                }
            ]
        });
        findChild(view, "intents.tabs").currentIndex = 1;
        waitForRendering(view);
        const shown = row => descendants(findChild(view, row)).filter(item => item.objectName === "intents.party" && item.visible).map(item => item.text);
        compare(shown("intents.directory.answered.basecamp.settings.open"), ["Basecamp"]);
        compare(shown("intents.directory.asked.basecamp.settings.open"), ["Basecamp,", "Web links"], "the impostor is a name of its own");
        pickFilter(view, 1, "Apps");
        waitForRendering(view);
        compare(findChild(view, "intents.directory.copy.basecamp.settings.open").value, "basecamp.settings.open · Asked by Basecamp", "only the app is an app");
    }

    // Every item under `item`, depth first.
    function descendants(item) {
        let all = [];
        for (let i = 0; i < item.children.length; ++i)
            all = all.concat([item.children[i]], descendants(item.children[i]));
        return all;
    }

    // Answered by / Asked by in one label column on every card, the names as
    // plain text in the same size, no badge; only a background module is
    // marked, in the secondary colour; a line with nobody on it is not there.
    function test_directory_rows_are_a_two_label_grid() {
        const view = makeView();
        findChild(view, "intents.tabs").currentIndex = 1;
        waitForRendering(view);
        const answered = findChild(view, "intents.directory.answered.wallet.send");
        const asked = findChild(view, "intents.directory.asked.wallet.send");
        verify(answered.visible && asked.visible);
        verify(!findChild(view, "intents.directory.asked.chain.watch").visible, "no Asked by line without a user");

        const label = row => row.children[0];
        const names = row => row.children[1];
        compare(label(answered).text, "Answered by");
        compare(label(asked).text, "Asked by");
        compare(label(answered).width, label(asked).width, "one label column");
        compare(names(answered).x, names(asked).x, "names start at one place");
        compare(names(answered).mapToItem(view, 0, 0).x, names(findChild(view, "intents.directory.answered.chain.watch")).mapToItem(view, 0, 0).x, "on every card");

        const card = findChild(view, "intents.directory.wallet.send");
        const rowTexts = descendants(answered).concat(descendants(asked)).filter(item => item.visible && item.font !== undefined);
        for (const text of rowTexts)
            compare(text.font.pixelSize, Theme.typography.primaryText, "one text size: " + text.text);
        compare(descendants(card).filter(item => item.labelItem !== undefined && item.iconItem !== undefined).length, 0, "no badges");

        const marks = descendants(answered).filter(item => item.objectName === "intents.party.module" && item.visible);
        compare(marks.length, 1, "only the background module is marked");
        compare(marks[0].text, "· background module");
        compare(marks[0].color, Theme.palette.textSecondary);
        const shown = descendants(answered).filter(item => item.objectName === "intents.party" && item.visible).map(item => item.text);
        compare(shown, ["Wallet,", "Signer"]);
    }

    // The intents with a card on the Directory page now.
    function directoryCards(view) {
        return ["basecamp.settings.open", "chain.watch", "wallet.send"].filter(intent => {
            const card = findChild(view, "intents.directory.copy." + intent);
            return card !== null && card.visible;
        });
    }

    // On a narrow card the names wrap, a background module's mark on its
    // own, and nothing runs under the copy button.
    function test_directory_names_wrap_clear_of_the_copy_button() {
        const view = makeView({
            width: 300,
            directory: [
                {
                    intent: "wallet.send",
                    providers: [
                        {
                            label: "A Rather Long Provider Name",
                            kind: "module"
                        }
                    ],
                    users: [
                        {
                            label: "Chat",
                            kind: "app"
                        },
                        {
                            label: "Notes",
                            kind: "app"
                        },
                        {
                            label: "Blockchain",
                            kind: "app"
                        }
                    ]
                }
            ]
        });
        findChild(view, "intents.tabs").currentIndex = 1;
        waitForRendering(view);
        const copy = findChild(view, "intents.directory.copy.wallet.send");
        const copyLeft = copy.mapToItem(view, 0, 0).x;
        const pieces = descendants(findChild(view, "intents.directory.wallet.send")).filter(item => item.visible && (item.objectName === "intents.party" || item.objectName === "intents.party.module"));
        compare(pieces.length, 5);
        for (const piece of pieces)
            verify(piece.mapToItem(view, piece.width, 0).x <= copyLeft, piece.text + " ends at " + piece.mapToItem(view, piece.width, 0).x + ", the copy button starts at " + copyLeft);
        const mark = pieces.find(item => item.objectName === "intents.party.module");
        verify(mark.mapToItem(view, 0, 0).y > pieces[0].mapToItem(view, 0, 0).y, "the mark wrapped to its own line");
    }

    // Picks a filter from the Directory's dropdown, as a click does.
    function pickFilter(view, index, text) {
        const combo = findChild(view, "intents.directory.filter");
        mouseClick(combo);
        tryVerify(() => combo.popup.opened, 3000, "the dropdown opens");
        let entry = null;
        tryVerify(() => (entry = combo.popupListView.itemAtIndex(index)) !== null, 3000);
        mouseClick(entry);
        tryVerify(() => !combo.popup.visible, 3000, "the dropdown closes");
        compare(combo.currentText, text);
        waitForRendering(view);
    }

    // The filter is a dropdown at the right of the top row, not a radio group.
    function test_directory_filter_is_a_dropdown_at_the_right() {
        const view = makeView();
        findChild(view, "intents.tabs").currentIndex = 1;
        waitForRendering(view);
        const combo = findChild(view, "intents.directory.filter");
        verify(combo && combo.visible);
        compare(combo.count, 3);
        compare(combo.currentText, "All");
        const card = findChild(view, "intents.directory.wallet.send");
        const right = combo.mapToItem(view, combo.width, 0).x;
        const cardRight = card.mapToItem(view, card.width, 0).x;
        verify(Math.abs(right - cardRight) <= 1, "its right edge is the cards' right edge: " + right + " vs " + cardRight);
        compare(findChild(view, "intents.directory.filter.app"), null, "no radio buttons");
        const before = combo.width;
        verify(combo.contentLabel.implicitWidth <= before, "the entry fits");
        pickFilter(view, 2, "Background modules");
        verify(combo.contentLabel.implicitWidth <= combo.width, "the widest entry fits");
        compare(combo.width, before, "one width whatever is picked");
    }

    // All / Apps / Background modules: the parties of that kind, and the
    // intents that have one. Basecamp itself shows under All only.
    function test_directory_filter_shows_the_right_subset() {
        const view = makeView();
        findChild(view, "intents.tabs").currentIndex = 1;
        waitForRendering(view);
        compare(directoryCards(view), ["basecamp.settings.open", "chain.watch", "wallet.send"]);

        pickFilter(view, 1, "Apps");
        waitForRendering(view);
        compare(directoryCards(view), ["basecamp.settings.open", "wallet.send"]);
        compare(findChild(view, "intents.directory.copy.wallet.send").value, "wallet.send · Answered by Wallet · Asked by Chat");
        compare(findChild(view, "intents.directory.copy.basecamp.settings.open").value, "basecamp.settings.open · Asked by Chat", "Basecamp is not an app");
        verify(!findChild(view, "intents.directory.answered.basecamp.settings.open").visible, "no Answered by line where the filter hid them all");

        pickFilter(view, 2, "Background modules");
        waitForRendering(view);
        compare(directoryCards(view), ["chain.watch", "wallet.send"]);
        compare(findChild(view, "intents.directory.copy.wallet.send").value, "wallet.send · Answered by Signer (background module)");
        verify(!findChild(view, "intents.directory.asked.wallet.send").visible, "no app among the users");

        pickFilter(view, 0, "All");
        waitForRendering(view);
        compare(directoryCards(view).length, 3);
    }

    function test_directory_filter_with_nothing_of_that_kind_says_so() {
        const view = makeView({
            directory: [testCase.directory[0]]
        });
        findChild(view, "intents.tabs").currentIndex = 1;
        waitForRendering(view);
        verify(!findChild(view, "intents.directory.hint").visible);
        pickFilter(view, 2, "Background modules");
        pickFilter(view, 1, "Apps");
        verify(!findChild(view, "intents.directory.hint").visible);
        const view2 = makeView({
            directory: [testCase.directory[2]]
        });
        findChild(view2, "intents.tabs").currentIndex = 1;
        waitForRendering(view2);
        pickFilter(view2, 2, "Background modules");
        waitForRendering(view2);
        const hint = findChild(view2, "intents.directory.hint");
        verify(hint.visible);
        compare(hint.text, "No background module provides or uses an intent.");
    }

    // A Never rule reads as one, with a Blocked badge, and revokes like any
    // other rule; Revoke all says blocked apps may ask again.
    function test_a_blocked_rule_is_marked_and_revocable() {
        const view = makeView({
            rules: testCase.rules.concat([testCase.blockedRule])
        });
        const badge = findChild(view, "intents.blocked.wallet.sign.spam_ui");
        verify(badge && badge.visible, "a Blocked badge");
        compare(badge.text, "Blocked");
        verify(!findChild(view, "intents.blocked.wallet.send.chat_ui").visible, "an Always rule has none");

        const spy = createTemporaryObject(spyComp, testCase, {
            target: view,
            signalName: "revokeRequested"
        });
        mouseClick(findChild(view, "intents.revoke.wallet.sign.spam_ui"));
        compare(spy.count, 1);
        compare(spy.signalArguments[0][0], "wallet.sign");
        compare(spy.signalArguments[0][1], "spam_ui");

        mouseClick(findChild(view, "intents.revokeAll"));
        const dialog = findChild(view, "intents.revokeAllConfirm");
        tryVerify(() => dialog.opened, 3000);
        const message = findChild(view, "intents.revokeAllConfirm.message").text;
        verify(message.indexOf("All 3 remembered") >= 0, message);
        verify(message.indexOf("Apps you blocked may ask again.") >= 0, message);
        mouseClick(findChild(view, "intents.revokeAllConfirm.cancel"));
        tryVerify(() => !dialog.visible, 3000);
    }

    function test_without_blocks_revoke_all_says_nothing_of_them() {
        const view = makeView();
        mouseClick(findChild(view, "intents.revokeAll"));
        const dialog = findChild(view, "intents.revokeAllConfirm");
        tryVerify(() => dialog.opened, 3000);
        verify(findChild(view, "intents.revokeAllConfirm.message").text.indexOf("blocked") < 0);
        mouseClick(findChild(view, "intents.revokeAllConfirm.cancel"));
        tryVerify(() => !dialog.visible, 3000);
    }

    function test_a_blocked_request_reads_blocked_in_history() {
        const view = makeView({
            history: [
                {
                    at: "2026-12-08T09:01:00Z",
                    intent: "wallet.sign",
                    requesterLabel: "Spam",
                    providerLabel: "",
                    outcome: "blocked"
                }
            ]
        });
        verify(view.historyText.indexOf("Spam · wallet.sign · Blocked") > 0, view.historyText);
    }

    // A blocked run is one entry with its count, and Clear counts every
    // request in it.
    function test_a_blocked_run_reads_as_one_entry_with_its_count() {
        const view = makeView({
            history: [
                {
                    at: "2026-12-08T09:03:00Z",
                    intent: "wallet.sign",
                    requesterLabel: "Spam",
                    providerLabel: "",
                    outcome: "blocked",
                    count: 3
                },
                testCase.history[1]]
        });
        findChild(view, "intents.tabs").currentIndex = 2;
        waitForRendering(view);
        compare(view.historyText.split("\n").length, 2, "one line for the run");
        verify(view.historyText.indexOf("Spam · wallet.sign · Blocked ×3") > 0, view.historyText);
        mouseClick(findChild(view, "intents.clearHistory"));
        const dialog = findChild(view, "intents.clearHistoryConfirm");
        tryVerify(() => dialog.opened, 3000);
        const message = findChild(view, "intents.clearHistoryConfirm.message").text;
        verify(message.indexOf("All 4 requests") >= 0, message);
        mouseClick(findChild(view, "intents.clearHistoryConfirm.cancel"));
        tryVerify(() => !dialog.visible, 3000);
    }

    // The blocked toast's link: Remembered, with that rule marked, until
    // another tab is picked.
    function test_show_rule_opens_remembered_and_marks_it() {
        const view = makeView({
            rules: testCase.rules.concat([testCase.blockedRule])
        });
        const tabs = findChild(view, "intents.tabs");
        tabs.currentIndex = 2;
        waitForRendering(view);
        view.showRule("wallet.sign", "spam_ui");
        compare(tabs.currentIndex, 0);
        const marked = findChild(view, "intents.rule.wallet.sign.spam_ui");
        const other = findChild(view, "intents.rule.wallet.send.chat_ui");
        compare(marked.borderColor, Theme.palette.primary);
        compare(other.borderColor, Theme.palette.border);
        tabs.currentIndex = 1;
        compare(marked.borderColor, Theme.palette.border, "the mark goes with another tab");
    }
}
