import QtQuick
import DataScope.MapPlugin

// US map: one dot per filtered row at its latitude/longitude, drawn by the
// C++ UsMapView (QPainter, in this plugin). The lat/lon columns are found automatically and
// can be changed with the two pickers. Hover a dot to see its row, or a
// state to see its name.
// The dashboard sets `backend` (a MapBackend) when it loads this file.
Item {
    id: root
    anchors.fill: parent

    // Light colours while the chart is captured for a PDF (set by PluginView).
    property bool printTheme: false
    readonly property QtObject theme: QtObject {
        readonly property color border2: root.printTheme ? "#d5dadd" : "#2f383d"
        readonly property color faint: root.printTheme ? "#8a9399" : "#5a6369"
        readonly property color hover: root.printTheme ? "#eef1f3" : "#22292d"
        readonly property color muted: root.printTheme ? "#5a6369" : "#8a9399"
        readonly property color text: root.printTheme ? "#1b2023" : "#e6e8ea"
    }

    property QtObject backend
    // Click a marker: filter the dashboard to its label (e.g. station.name =
    // Glassboro); click it again to clear. Needs a Label column.
    signal filterRequested(string column, string value)
    // Set by the dashboard while it captures the map for an export.
    property bool exporting: false

    function reload() {
        if (root.backend)
            root.backend.fillMap(map)
    }

    // Up to 150 px each, narrower so all three fit in a small card.
    readonly property real pickerWidth: Math.max(90, Math.min(150, (width - 16 - 2 * 12) / 3))

    Row {
        id: pickers
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.margins: 8
        spacing: 12
        visible: root.backend && root.backend.numberColumns.length > 0 && !root.exporting

        ColumnPicker {
            width: root.pickerWidth
            label: qsTr("Latitude")
            options: root.backend ? root.backend.numberColumns : []
            current: root.backend ? root.backend.latColumn : ""
            onPicked: function(value) { root.backend.latColumn = value }
        }

        ColumnPicker {
            width: root.pickerWidth
            label: qsTr("Longitude")
            options: root.backend ? root.backend.numberColumns : []
            current: root.backend ? root.backend.lonColumn : ""
            onPicked: function(value) { root.backend.lonColumn = value }
        }

        // Names the markers when there are few places ("Glassboro").
        ColumnPicker {
            readonly property string noneText: qsTr("(none)")
            width: root.pickerWidth
            visible: root.backend !== null && root.backend.textColumns.length > 0
            label: qsTr("Label")
            options: root.backend ? [noneText].concat(root.backend.textColumns) : []
            current: root.backend && root.backend.labelColumn !== "" ? root.backend.labelColumn : noneText
            onPicked: function(value) { root.backend.labelColumn = (value === noneText ? "" : value) }
        }
    }

    // How many rows are on the map, and why any are not (bottom right, clear of
    // the pickers even in a narrow card).
    Text {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: 12
        anchors.bottomMargin: 8
        z: 5
        visible: root.backend && root.backend.hasCoordinates
                 && map.pointCount + root.backend.outside > 0
        text: !root.backend ? ""
              : qsTr("%1 on the map").arg(map.pointCount)
                + (map.placeCount > 0 && map.placeCount < map.pointCount
                   ? (map.placeCount === 1 ? qsTr(" · 1 place") : qsTr(" · %1 places").arg(map.placeCount))
                   : "")
                + (root.backend.outside > 0
                   ? qsTr(" · %1 outside the lower 48").arg(root.backend.outside) : "")
                + (root.backend.missing > 0
                   ? qsTr(" · %1 without coordinates").arg(root.backend.missing) : "")
        color: root.theme.muted
        font.pixelSize: 11
    }

    UsMapView {
        id: map
        printTheme: root.printTheme
        // Exports zoom in to the points (with a small whole-US inset).
        fitToPoints: root.exporting
        anchors.top: pickers.visible ? pickers.bottom : parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 4

        TapHandler {
            enabled: !root.exporting
            onTapped: {
                if (root.backend && root.backend.labelColumn !== "" && map.hoveredValue !== "")
                    root.filterRequested(root.backend.labelColumn, map.hoveredValue)
            }
        }
    }

    // Tooltip: the hovered place (its label, how many rows, the first row's
    // values), or the hovered state's name. Not in exports.
    Rectangle {
        id: tip
        readonly property bool onPlace: map.hoveredRow >= 0 && root.backend !== null
        readonly property string title: onPlace
                                         ? (map.hoveredLabel !== "" ? map.hoveredLabel
                                                                    : qsTr("%1 rows here").arg(map.hoveredCount))
                                         : map.hoveredState
        readonly property string body: {
            if (!onPlace)
                return ""
            const summary = root.backend.rowSummary(map.hoveredRow)
            const hint = root.backend.labelColumn !== "" && map.hoveredValue !== ""
                         ? "\n" + qsTr("Click to filter by %1 (again to clear)").arg(root.backend.labelColumn)
                         : ""
            if (map.hoveredCount > 1)
                return (map.hoveredLabel !== "" ? qsTr("%1 rows here").arg(map.hoveredCount) + "\n" : "")
                       + qsTr("First row:") + "\n" + summary + hint
            return summary + hint
        }
        visible: !root.exporting && title !== ""
        x: Math.min(map.x + map.hoverPosition.x + 14, root.width - width - 4)
        y: Math.min(map.y + map.hoverPosition.y + 14, root.height - height - 4)
        z: 20
        width: Math.max(tipTitle.implicitWidth, tipText.implicitWidth) + 18
        height: tipColumn.implicitHeight + 12
        radius: 4
        color: root.theme.hover
        border.color: root.theme.border2

        Column {
            id: tipColumn
            anchors.centerIn: parent
            spacing: 3
            Text {
                id: tipTitle
                text: tip.title
                color: root.theme.text
                font.pixelSize: 12
                font.bold: tip.onPlace
            }
            Text {
                id: tipText
                visible: text !== ""
                text: tip.body
                color: root.theme.muted
                font.pixelSize: 11
                lineHeight: 1.2
            }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: !root.backend || !root.backend.hasCoordinates
        text: !root.backend || root.backend.rowCount === 0
              ? qsTr("Load a dataset with latitude and longitude")
              : qsTr("No latitude/longitude columns found.\nPick them above if they have other names.")
        horizontalAlignment: Text.AlignHCenter
        color: root.theme.faint
        font.pixelSize: 13
    }

    Connections {
        target: root.backend
        function onChanged() { root.reload() }
    }

    onBackendChanged: reload()
}
