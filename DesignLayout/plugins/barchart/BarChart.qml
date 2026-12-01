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

    BarSeries {
        id: series
        barWidth: 0.8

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
            label: qsTr("Value")
            color: "#4f9a86"
            borderColor: "#4f9a86"
            values: chart.backend ? chart.backend.values : []
        }
    }

    Text {
        anchors.centerIn: parent
        visible: !chart.backend || chart.backend.pointCount === 0
        text: qsTr("Load a dataset to see this chart")
        color: chart.theme.faint
        font.pixelSize: 13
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
        setTicks(axisY, backend ? backend.yAxisFromZero : null)
    }

    Connections {
        target: chart.backend
        function onChanged() { chart.reload() }
    }

    onBackendChanged: reload()
    Component.onCompleted: reload()
}
