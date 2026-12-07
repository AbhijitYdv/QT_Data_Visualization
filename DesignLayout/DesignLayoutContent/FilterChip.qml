import QtQuick

// Header chip for the active filter: "region = NJ  ✕". Clicking it (or Esc)
// clears the filter. Hidden when there is no filter.
Rectangle {
    id: root

    readonly property string column: graphController.filterColumnName
    readonly property bool active: graphController.rowCount > 0
                                   && column !== "" && column !== "(none)"
    readonly property string valueText: graphController.filterValue !== ""
                                        ? graphController.filterValue : qsTr("(blank)")

    property real maxWidth: 420

    function clear() {
        if (active)
            graphController.toggleFilter(column, graphController.filterValue)
    }

    visible: active
    width: Math.max(0, Math.min(row.implicitWidth + 24, maxWidth))
    clip: true
    height: 28
    radius: 14
    color: mouse.containsMouse ? "#24403a" : "#1f3530"
    border.color: "#4f9a86"

    Row {
        id: row
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: parent.left
        anchors.leftMargin: 12
        spacing: 8

        Text {
            width: Math.max(0, Math.min(implicitWidth, root.maxWidth - 44))
            elide: Text.ElideRight
            text: qsTr("Filter: <b>%1</b> = %2").arg(root.column).arg(root.valueText)
            textFormat: Text.StyledText
            color: "#e6e8ea"
            font.pixelSize: 12
        }
        Text {
            text: "✕"
            color: mouse.containsMouse ? "#e6e8ea" : "#8a9399"
            font.pixelSize: 12
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clear()
    }

    Shortcut {
        sequence: "Esc"
        enabled: root.active
        onActivated: root.clear()
    }
}
