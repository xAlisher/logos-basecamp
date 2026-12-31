pragma Singleton
import QtQuick

QtObject {
    readonly property url logo:       Qt.resolvedUrl("logos-lambda.svg")
    readonly property url tents:      Qt.resolvedUrl("tent.png")

    // A window's own buttons.
    readonly property url windowMinimize: Qt.resolvedUrl("window-minimize.svg")
    readonly property url windowMaximize: Qt.resolvedUrl("window-maximize.svg")
    readonly property url windowRestore:  Qt.resolvedUrl("window-restore.svg")
    readonly property url windowClose:    Qt.resolvedUrl("window-close.svg")
}
