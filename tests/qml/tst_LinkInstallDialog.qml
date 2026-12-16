import QtQuick
import QtTest

import "../../src/Basecamp/Shell"

// The link dialog (docs/experiments/DEEPLINK-INSTALL.md), instantiated for
// real: what each phase shows, and what a click reports. The backend's checks
// are unit-tested (link_install_flow_test); here the dialog must not send
// more than the person checked, and Cancel must send nothing but cancel.
TestCase {
    id: testCase
    name: "LinkInstallDialog"
    when: windowShown
    width: 640
    height: 720

    readonly property var repo: ({
        url: "https://apps.example.org/logos-repo.json",
        displayName: "Example Apps", added: false, enabled: false,
        unsigned: true, signers: [], sameNameAs: ""
    })

    function readyState(apps, single, repoOverride) {
        return { phase: "ready", single: single, message: "",
                 repository: repoOverride || testCase.repo, apps: apps }
    }

    readonly property var threeApps: [
        { name: "a_ui", displayName: "A", version: "1.0.0", size: 2048, status: "available", checked: true },
        { name: "b_ui", displayName: "B", version: "1.0.0", size: 2048, status: "available", checked: false },
        { name: "c_ui", displayName: "C", version: "1.0.0", size: 0, status: "installed", checked: false },
        { name: "ghost_ui", displayName: "ghost_ui", status: "not_found", checked: false }
    ]

    Component {
        id: dialogComp
        LinkInstallDialog {}
    }

    SignalSpy { id: confirmedSpy; signalName: "confirmed" }
    SignalSpy { id: cancelledSpy; signalName: "cancelled" }
    SignalSpy { id: retrySpy; signalName: "retryRequested" }

    function deepFind(node, name) {
        if (!node)
            return null
        if (node.objectName === name)
            return node
        var kids = []
        if (node.children)
            for (var i = 0; i < node.children.length; ++i)
                kids.push(node.children[i])
        if (node.contentItem && kids.indexOf(node.contentItem) < 0)
            kids.push(node.contentItem)
        for (var j = 0; j < kids.length; ++j) {
            var hit = deepFind(kids[j], name)
            if (hit)
                return hit
        }
        return null
    }

    function make() {
        var dlg = dialogComp.createObject(testCase)
        confirmedSpy.target = dlg; confirmedSpy.clear()
        cancelledSpy.target = dlg; cancelledSpy.clear()
        retrySpy.target = dlg; retrySpy.clear()
        return dlg
    }

    function confirmButton(dlg) {
        for (var i = 0; i < dlg.rightActions.length; ++i)
            if (dlg.rightActions[i].objectName === "linkInstallConfirm")
                return dlg.rightActions[i]
        return null
    }

    function test_opens_on_loading_and_closes_on_idle() {
        var dlg = make()
        verify(!dlg.visible)
        dlg.linkState = { phase: "loading", repository: { url: testCase.repo.url } }
        tryVerify(function () { return dlg.opened }, 3000)
        compare(dlg.title, "Opening a link")
        verify(deepFind(dlg.contentItem, "linkInstallSpinner").visible)
        dlg.linkState = { phase: "idle" }
        tryVerify(function () { return !dlg.visible }, 3000)
        // Closed by the backend: not the person's cancel.
        compare(cancelledSpy.count, 0)
        dlg.destroy()
    }

    function test_one_app_is_checked_and_one_button_names_it() {
        var dlg = make()
        dlg.linkState = readyState([testCase.threeApps[0]], true)
        tryVerify(function () { return dlg.opened }, 3000)
        compare(dlg.title, "Install A?")
        var button = confirmButton(dlg)
        compare(button.text, "Add and install")
        verify(button.enabled)
        compare(dlg.checkedNames, ["a_ui"])
        verify(deepFind(dlg.contentItem, "linkInstallProvenance").visible)
        button.clicked()
        compare(confirmedSpy.count, 1)
        compare(confirmedSpy.signalArguments[0][0], ["a_ui"])
        dlg.linkState = { phase: "idle" }
        tryVerify(function () { return !dlg.visible }, 3000)
        compare(cancelledSpy.count, 0)
        dlg.destroy()
    }

    function test_several_apps_check_and_uncheck() {
        var dlg = make()
        dlg.linkState = readyState(testCase.threeApps, false)
        tryVerify(function () { return dlg.opened }, 3000)
        compare(dlg.title, "Install apps?")
        compare(dlg.checkedNames, ["a_ui"])
        // The list sizes itself to its rows once they are laid out.
        tryVerify(function () {
            var c = deepFind(dlg.contentItem, "linkInstallAppCheck_b_ui")
            return c && c.visible
        }, 3000, "b_ui's checkbox")
        tryVerify(function () { return deepFind(dlg.contentItem, "linkInstallAppStatus_ghost_ui") !== null }, 3000)
        var b = deepFind(dlg.contentItem, "linkInstallAppCheck_b_ui")
        b.clicked()
        compare(dlg.checkedNames, ["a_ui", "b_ui"])
        compare(confirmButton(dlg).text, "Add and install 2 apps")
        // Installed and missing rows carry a status, never a checkbox.
        verify(!deepFind(dlg.contentItem, "linkInstallAppCheck_c_ui").visible)
        compare(deepFind(dlg.contentItem, "linkInstallAppStatus_c_ui").text, "Installed")
        compare(deepFind(dlg.contentItem, "linkInstallAppStatus_ghost_ui").text, "Not in this repository")
        deepFind(dlg.contentItem, "linkInstallAppCheck_a_ui").clicked()
        deepFind(dlg.contentItem, "linkInstallAppCheck_b_ui").clicked()
        compare(dlg.checkedNames, [])
        // Nothing checked, repository not added: it can still add the repository alone.
        compare(confirmButton(dlg).text, "Add repository")
        dlg.destroy()
    }

    function test_nothing_to_do_disables_the_button() {
        var dlg = make()
        var added = Object.assign({}, testCase.repo, { added: true, enabled: true })
        dlg.linkState = readyState([testCase.threeApps[2]], true, added)
        tryVerify(function () { return dlg.opened }, 3000)
        verify(!confirmButton(dlg).enabled)
        compare(deepFind(dlg.contentItem, "linkInstallRepositoryState").text, "Already in your repositories.")
        dlg.destroy()
    }

    function test_cancel_sends_only_cancel() {
        var dlg = make()
        dlg.linkState = readyState(testCase.threeApps, false)
        tryVerify(function () { return dlg.opened }, 3000)
        dlg.close()
        tryVerify(function () { return !dlg.visible }, 3000)
        compare(cancelledSpy.count, 1)
        compare(confirmedSpy.count, 0)
        dlg.destroy()
    }

    function test_unreachable_offers_retry_and_no_install() {
        var dlg = make()
        dlg.linkState = { phase: "unreachable", message: "it timed out",
                          repository: { url: testCase.repo.url } }
        tryVerify(function () { return dlg.opened }, 3000)
        verify(!confirmButton(dlg).visible)
        var problem = deepFind(dlg.contentItem, "linkInstallProblem")
        verify(problem.visible)
        // The reason as a sentence: capitalised, with a stop.
        verify(problem.text.indexOf("It timed out.") >= 0)
        for (var i = 0; i < dlg.rightActions.length; ++i)
            if (dlg.rightActions[i].objectName === "linkInstallRetry") {
                verify(dlg.rightActions[i].visible)
                dlg.rightActions[i].clicked()
            }
        compare(retrySpy.count, 1)
        compare(confirmedSpy.count, 0)
        dlg.destroy()
    }

    function test_unsigned_and_same_name_are_said() {
        var dlg = make()
        var r = Object.assign({}, testCase.repo, { sameNameAs: "Logos Official" })
        dlg.linkState = readyState([testCase.threeApps[0]], true, r)
        tryVerify(function () { return dlg.opened }, 3000)
        compare(deepFind(dlg.contentItem, "linkInstallTrust").text, "Unsigned. Nobody vouches for these apps.")
        verify(deepFind(dlg.contentItem, "linkInstallSameName").visible)
        dlg.destroy()
    }

    function test_more_than_twenty_cannot_be_confirmed() {
        var dlg = make()
        var apps = []
        for (var i = 0; i < 21; ++i)
            apps.push({ name: "app_" + i, displayName: "App " + i, status: "available", checked: true })
        dlg.linkState = readyState(apps, false)
        tryVerify(function () { return dlg.opened }, 3000)
        compare(dlg.checkedNames.length, 21)
        verify(!confirmButton(dlg).enabled)
        verify(deepFind(dlg.contentItem, "linkInstallTooMany").visible)
        dlg.destroy()
    }
}
