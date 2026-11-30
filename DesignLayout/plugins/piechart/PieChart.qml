import QtQuick
import QtCharts

// Donut chart: share of rows (or of the Y total) per category of a text
// column. The 7 largest groups get a slice; the rest are merged into "Other".
// When it groups by the filter column it shows every group (all rows, so the
// filtered group can be compared with the rest), pulls out the filtered one,
// and says so in the middle: "Rows · every region" / "Northeast: 11 (18%)".
// The dashboard sets `backend` (a PieBackend) when it loads this file.
Item {
    id: root
    anchors.fill: parent

    property QtObject backend

    // Not called `palette`: that name is taken by Item (Qt 6.12 warns).
    readonly property var sliceColors: ["#4f9a86", "#c0874f", "#5b8cc4", "#b46aa8",
                                    "#c9b458", "#6aa86f", "#c4655b"]
    readonly property color otherColor: "#4a5358"

    function fmt(v) {
        return Number(v.toPrecision(5)).toLocaleString(Qt.locale(), "f",
                                                       Number.isInteger(v) ? 0 : 2)
    }

    function reload() {
        pie.clear()
        const b = root.backend
        if (!b)
            return
        for (let i = 0; i < b.labels.length; ++i) {
            const share = b.total > 0 ? Math.round(b.values[i] / b.total * 100) : 0
            const slice = pie.append(qsTr("%1  %2%").arg(b.labels[i]).arg(share), b.values[i])
            const isOther = b.hasOther && i === b.labels.length - 1
            slice.color = isOther ? root.otherColor : root.sliceColors[i % root.sliceColors.length]
            slice.borderColor = "#1b2023"
            slice.borderWidth = 2
            slice.exploded = i === b.highlight
            slice.explodeDistanceFactor = 0.12
        }
    }

    Row {
        id: pickers
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 8
        spacing: 12
        visible: root.backend && root.backend.groupOptions.length > 0

        ColumnPicker {
            width: Math.min(180, (pickers.width - 12) / 2)
            label: qsTr("Group by")
            options: root.backend ? root.backend.groupOptions : []
            current: root.backend ? root.backend.groupColumn : ""
            onPicked: function(value) { root.backend.groupColumn = value }
        }

        ColumnPicker {
            id: sizePicker
            width: Math.min(180, (pickers.width - 12) / 2)
            label: qsTr("Slice size")
            options: root.backend && root.backend.yColumn !== ""
                     ? [qsTr("Row count"), qsTr("Sum of %1").arg(root.backend.yColumn)]
                     : [qsTr("Row count")]
            current: root.backend && root.backend.sumsY ? options[options.length - 1] : options[0]
            onPicked: function(value) { root.backend.sumsY = value !== options[0] }
        }
    }

    ChartView {
        id: chart
        anchors.top: pickers.visible ? pickers.bottom : parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        antialiasing: true
        backgroundColor: "transparent"
        plotAreaColor: "transparent"
        margins.top: 0
        margins.bottom: 0
        margins.left: 0
        margins.right: 0
        legend.alignment: Qt.AlignRight
        legend.labelColor: "#aab2b8"
        legend.font.pixelSize: 11
        legend.visible: pie.count > 0

        PieSeries {
            id: pie
            size: 0.85
            holeSize: 0.5
        }
    }

    // Total in the middle of the donut. When the filtered group is pulled
    // out, the total is of every group, so say that and show the group's own number.
    readonly property bool showsAllGroups: backend !== null && backend.highlight >= 0

    Column {
        x: chart.x + chart.plotArea.x + chart.plotArea.width / 2 - width / 2
        y: chart.y + chart.plotArea.y + chart.plotArea.height / 2 - height / 2
        visible: pie.count > 0
        spacing: 2

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.backend ? root.fmt(root.backend.total) : ""
            color: "#e6e8ea"
            font.pixelSize: 16
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: !root.backend ? ""
                  : root.showsAllGroups ? qsTr("%1 · every %2").arg(root.backend.valueName)
                                                            .arg(root.backend.groupColumn)
                  : root.backend.valueName
            color: "#8a9399"
            font.pixelSize: 10
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: root.showsAllGroups
            text: {
                const b = root.backend
                if (!root.showsAllGroups)
                    return ""
                const v = b.values[b.highlight]
                const share = b.total > 0 ? Math.round(v / b.total * 100) : 0
                return qsTr("%1: %2 (%3%)").arg(b.labels[b.highlight]).arg(root.fmt(v)).arg(share)
            }
            color: root.sliceColors[Math.max(0, root.backend ? root.backend.highlight : 0) % root.sliceColors.length]
            font.pixelSize: 11
            topPadding: 2
        }
    }

    Text {
        anchors.centerIn: parent
        visible: pie.count === 0
        text: !root.backend || root.backend.rowCount === 0 ? qsTr("Load a dataset to see this chart")
              : root.backend.groupOptions.length === 0 ? qsTr("No text column to group by")
              : qsTr("Nothing to show for this column")
        color: "#5a6369"
        font.pixelSize: 13
    }

    Connections {
        target: root.backend
        function onChanged() { root.reload() }
    }

    onBackendChanged: reload()
}
