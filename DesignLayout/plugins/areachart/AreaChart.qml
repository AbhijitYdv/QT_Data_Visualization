import QtQuick
import QtCharts

// Area chart: the same X/Y data as the line chart, filled down to the
// bottom of the plot. Uses a date axis when the X column holds dates.
// The dashboard sets `backend` (a SeriesBackend) when it loads this file.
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
    readonly property bool isDate: backend ? backend.xIsDate : false

    anchors.fill: parent
    legend.visible: false
    antialiasing: true
    backgroundColor: "transparent"
    plotAreaColor: "transparent"
    margins.top: 4
    margins.bottom: 4
    margins.left: 4
    margins.right: 4

    CategoryAxis {
        id: axisX
        visible: !chart.isDate
        labelsPosition: CategoryAxis.AxisLabelsPositionOnValue
        labelsColor: chart.theme.muted
        labelsFont.pixelSize: 10
        gridLineColor: chart.theme.grid
        color: chart.theme.axis
    }

    DateTimeAxis {
        id: dateAxisX
        visible: chart.isDate
        min: new Date(chart.backend ? chart.backend.minX : 0)
        max: new Date(chart.backend ? chart.backend.maxX : 1)
        format: "MMM d"
        tickCount: 6
        labelsColor: chart.theme.muted
        labelsFont.pixelSize: 10
        gridLineColor: chart.theme.grid
        color: chart.theme.axis
    }

    CategoryAxis {
        id: axisY
        // Starts at 0 so the filled area means something (unless the data goes negative).
        labelsPosition: CategoryAxis.AxisLabelsPositionOnValue
        labelsColor: chart.theme.muted
        labelsFont.pixelSize: 10
        gridLineColor: chart.theme.grid
        color: chart.theme.axis
    }

    AreaSeries {
        axisX: axisX
        axisY: axisY
        visible: !chart.isDate
        color: "#404f9a86"       // teal at 25% opacity
        borderColor: "#4f9a86"
        borderWidth: 2
        upperSeries: LineSeries { id: valueLine }
    }

    AreaSeries {
        axisX: dateAxisX
        axisY: axisY
        visible: chart.isDate
        color: "#404f9a86"
        borderColor: "#4f9a86"
        borderWidth: 2
        upperSeries: LineSeries { id: dateLine }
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
        setTicks(axisX, backend ? backend.xAxis : null)
        setTicks(axisY, backend ? backend.yAxisFromZero : null)
        valueLine.clear()
        dateLine.clear()
        // Read xIsDate from the backend, not `isDate`: this can run before
        // that binding has caught up with the same `changed` signal.
        if (backend) // one C++ call fills the series
            backend.fillSeries(backend.xIsDate ? dateLine : valueLine)
    }

    Connections {
        target: chart.backend
        function onChanged() { chart.reload() }
    }

    onBackendChanged: reload()
}
