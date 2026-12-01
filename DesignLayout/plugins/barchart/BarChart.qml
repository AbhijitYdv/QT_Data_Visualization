import QtQuick
import QtCharts

// Bar chart view, shipped inside the bar chart plugin.
// The dashboard sets `backend` (a BarBackend) when it loads this file.
ChartView {
    id: chart
    // Light colours while the chart is captured for a PDF (set by PluginView).
    property bool printTheme: false
    readonly property QtObject theme: QtObject {
        readonly property color axis: chart.printTheme ? "#b9c1c6" : "#2a3034"
        readonly property color faint: chart.printTheme ? "#8a9399" : "#5a6369"
        readonly property color grid: chart.printTheme ? "#e6e9eb" : "#262c30"
        readonly property color muted: chart.printTheme ? "#5a6369" : "#8a9399"
    }

    property QtObject backend

    anchors.fill: parent
    legend.visible: false
    antialiasing: true
    backgroundColor: "transparent"
    plotAreaColor: "transparent"
    margins.top: 4
    margins.bottom: 4
    margins.left: 4
    margins.right: 4

    // Share of each category slot a bar fills (also used by the hover outline;
    // BarSeries.barWidth can't be used in bindings, it has no change signal).
    readonly property real barFraction: 0.8

    BarSeries {
        id: series
        barWidth: chart.barFraction

        axisX: BarCategoryAxis {
            id: axisX
            categories: chart.backend ? chart.backend.labels : []
            labelsColor: chart.theme.muted
            labelsFont.pixelSize: 10
            gridVisible: false
            color: chart.theme.axis
        }

        // Bars start from 0 (unless the data goes negative), round ticks.
        axisY: CategoryAxis {
            id: axisY
            labelsPosition: CategoryAxis.AxisLabelsPositionOnValue
            labelsColor: chart.theme.muted
            labelsFont.pixelSize: 10
            gridLineColor: chart.theme.grid
            color: chart.theme.axis
        }

        BarSet {
            id: barSet
            label: qsTr("Value")
            color: "#4f9a86"
            borderColor: "#4f9a86"
            values: chart.backend ? chart.backend.values : []

            onHovered: function(status, index) {
                if (status && !chart.exporting && chart.backend) {
                    chart.hoverIndex = index
                    chart.hoverInfo = chart.backend.barInfo(index)
                } else if (!status && index === chart.hoverIndex) {
                    chart.clearHover()
                }
            }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: !chart.backend || chart.backend.pointCount === 0
        text: qsTr("Load a dataset to see this chart")
        color: chart.theme.faint
        font.pixelSize: 13
    }

    // ---------------- Hover: the bar under the cursor -> lighter bar + tooltip ----------------
    property bool exporting: false
    property int hoverIndex: -1
    property var hoverInfo: ({})
    property point hoverPos: Qt.point(0, 0)
    function clearHover() {
        hoverIndex = -1
        hoverInfo = ({})
    }

    // The hovered bar, outlined (drawn over the bar; works on every Qt 6 version).
    Rectangle {
        readonly property int n: chart.backend ? chart.backend.values.length : 0
        readonly property real slot: n > 0 ? chart.plotArea.width / n : 0
        readonly property real value: chart.hoverIndex >= 0 && n > 0 ? chart.backend.values[chart.hoverIndex] : 0
        readonly property point barTop: chart.hoverIndex >= 0 ? chart.mapToPosition(Qt.point(chart.hoverIndex, value), series) : Qt.point(0, 0)
        readonly property point barBase: chart.hoverIndex >= 0 ? chart.mapToPosition(Qt.point(chart.hoverIndex, 0), series) : Qt.point(0, 0)
        visible: chart.hoverIndex >= 0 && n > 0
        x: chart.plotArea.x + slot * chart.hoverIndex + slot * (1 - chart.barFraction) / 2 - 1
        y: Math.min(barTop.y, barBase.y) - 1
        width: slot * chart.barFraction + 2
        height: Math.abs(barBase.y - barTop.y) + 2
        color: "#337cc2ad"
        border.color: "#e6e8ea"
        border.width: 1.5
    }
    onExportingChanged: clearHover()

    HoverHandler {
        enabled: !chart.exporting
        onPointChanged: chart.hoverPos = point.position
        onHoveredChanged: if (!hovered) chart.clearHover()
    }

    Rectangle {
        visible: chart.hoverIndex >= 0
        z: 20
        x: Math.max(4, Math.min(chart.hoverPos.x + 14, chart.width - width - 4))
        y: Math.max(4, Math.min(chart.hoverPos.y + 14, chart.height - height - 4))
        width: tipColumn.implicitWidth + 18
        height: tipColumn.implicitHeight + 12
        radius: 4
        color: "#22292d"
        border.color: "#2f383d"

        Column {
            id: tipColumn
            anchors.centerIn: parent
            spacing: 3
            Text {
                text: chart.hoverInfo.title || ""
                color: "#e6e8ea"
                font.pixelSize: 12
                font.bold: true
            }
            Repeater {
                model: chart.hoverInfo.lines || []
                Text {
                    required property string modelData
                    text: modelData
                    color: "#8a9399"
                    font.pixelSize: 11
                }
            }
        }
    }

    // Round ticks with short labels ("2M") from the backend (axisticks.h).
    // CategoryAxis, because ValueAxis can only format labels with printf.
    function setTicks(axis, ticks) {
        const old = axis.categoriesLabels
        for (let i = old.length - 1; i >= 0; --i)
            axis.remove(old[i])
        const t = ticks && ticks.values ? ticks : { min: 0, max: 1, values: [0, 1], labels: ["0", "1"] }
        axis.min = t.min
        axis.max = t.max
        // Just below min, so the first tick (often "0") gets its label too.
        axis.startValue = t.min - (t.max - t.min) * 1e-6
        for (let i = 0; i < t.values.length; ++i)
            axis.append(t.labels[i], t.values[i])
    }

    function reload() {
        clearHover()
        setTicks(axisY, backend ? backend.yAxisFromZero : null)
    }

    Connections {
        target: chart.backend
        function onChanged() { chart.reload() }
    }

    onBackendChanged: reload()
    Component.onCompleted: reload()
}
