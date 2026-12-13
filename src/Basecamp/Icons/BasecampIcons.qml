pragma Singleton
import QtQuick

QtObject {
    readonly property url logo:       Qt.resolvedUrl("logos-lambda.svg")
    readonly property url tents:      Qt.resolvedUrl("tent.png")
    readonly property url dashboard:  Qt.resolvedUrl("dashboard.svg")
    readonly property url layout:     Qt.resolvedUrl("layout.svg")
    readonly property url search:     Qt.resolvedUrl("search.svg")
    readonly property url bell:       Qt.resolvedUrl("bell.svg")
    readonly property url bellOff:    Qt.resolvedUrl("bell-off.svg")
    readonly property url filter:     Qt.resolvedUrl("filter.svg")
    readonly property url modules:    Qt.resolvedUrl("module.svg")
    readonly property url settings:   Qt.resolvedUrl("settings.svg")
    readonly property url workspace:  Qt.resolvedUrl("workspace.svg")
}
