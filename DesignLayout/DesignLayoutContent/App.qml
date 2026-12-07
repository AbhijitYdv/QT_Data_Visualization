import QtCore
import QtQuick
import DesignLayout

// The window has a sensible laptop size and the dashboard fills it.
// Size and maximized state are remembered between runs.
Window {
    id: window
    width: 1440
    height: 900
    minimumWidth: 1000
    minimumHeight: 640
    visible: true
    title: graphController.fileName !== ""
           ? qsTr("DataScope — %1").arg(graphController.fileName) : "DataScope"
    color: "#171b1e"

    Settings {
        id: windowSettings
        category: "window"
        property int width: 1440
        property int height: 900
        property bool maximized: false
    }

    Component.onCompleted: {
        width = Math.max(minimumWidth, windowSettings.width)
        height = Math.max(minimumHeight, windowSettings.height)
        if (windowSettings.maximized)
            showMaximized()
    }
    onClosing: {
        windowSettings.maximized = visibility === Window.Maximized
        if (!windowSettings.maximized) {
            windowSettings.width = width
            windowSettings.height = height
        }
    }

    Main {
        id: mainScreen
        anchors.fill: parent
    }
}
