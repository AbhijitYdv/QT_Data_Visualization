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
    margins.bottom: 20   // room for the X axis title
    margins.left: 22     // room for the Y axis title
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
        id: valueSeries
        axisX: axisX
        axisY: axisY
        visible: !chart.isDate
        color: "#404f9a86"       // teal at 25% opacity
        borderColor: "#4f9a86"
        borderWidth: 2
        upperSeries: LineSeries { id: valueLine }
    }

    AreaSeries {
        id: dateSeries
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

    // ---------------- Axis titles: Y on the left (turned), X along the bottom ----------------
    // With the axis unit when the numbers are big: "population (millions)".
    property var xTicks: null
    property var yTicks: null
    function withUnit(title, ticks) {
        return ticks && ticks.unit ? title + " (" + ticks.unit + ")" : title
    }
    Text {
        text: chart.backend ? chart.withUnit(chart.backend.yTitle, chart.yTicks) : ""
        visible: text !== ""
        color: chart.theme.muted
        font.pixelSize: 11
        width: Math.min(implicitWidth, chart.plotArea.height)
        elide: Text.ElideRight
        rotation: -90
        x:  10 - width / 2
        y:  chart.plotArea.y + chart.plotArea.height / 2 - height / 2
    }
    Text {
        text: chart.backend ? chart.withUnit(chart.backend.xTitle, chart.isDate ? null : chart.xTicks) : ""
        visible: text !== ""
        color: chart.theme.muted
        font.pixelSize: 11
        width: Math.min(implicitWidth, chart.plotArea.width)
        elide: Text.ElideRight
        horizontalAlignment: Text.AlignHCenter
        x:  chart.plotArea.x + chart.plotArea.width / 2 - width / 2
        y:  chart.height - height - 1
    }

    // ---------------- Hover: nearest point -> ring + tooltip (not in exports) ----------------
    property bool exporting: false
    property int hoverIndex: -1
    property var hoverInfo: ({})
    property point hoverPos: Qt.point(0, 0)
    readonly property var hoverSeries: isDate ? dateSeries : valueSeries

    function inPlot(pos) {
        const a = plotArea
        return pos.x >= a.x && pos.x <= a.x + a.width && pos.y >= a.y && pos.y <= a.y + a.height
    }
    function updateHover(pos) {
        if (!backend || exporting || backend.pointCount === 0 || !inPlot(pos)) {
            clearHover()
            return
        }
        const v = mapToValue(pos, hoverSeries)
        const xRange = isDate ? dateAxisX.max.getTime() - dateAxisX.min.getTime() : axisX.max - axisX.min
        const yRange = axisY.max - axisY.min
        const i = backend.nearestPoint(v.x, v.y, xRange / plotArea.width, yRange / plotArea.height, 24)
        if (i !== hoverIndex) {
            hoverIndex = i
            hoverInfo = i >= 0 ? backend.pointInfo(i) : ({})
        }
        hoverPos = pos
    }
    function clearHover() {
        hoverIndex = -1
        hoverInfo = ({})
    }
    onExportingChanged: clearHover()

    HoverHandler {
        enabled: !chart.exporting
        onPointChanged: chart.updateHover(point.position)
        onHoveredChanged: if (!hovered) chart.clearHover()
    }

    Rectangle {
        readonly property point at: chart.hoverIndex >= 0
            ? chart.mapToPosition(Qt.point(chart.hoverInfo.x, chart.hoverInfo.y), chart.hoverSeries)
            : Qt.point(0, 0)
        visible: chart.hoverIndex >= 0
        x: at.x - width / 2
        y: at.y - height / 2
        width: 12
        height: 12
        radius: 6
        color: "transparent"
        border.color: "#e6e8ea"
        border.width: 2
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
        xTicks = backend ? backend.xAxis : null
        yTicks = backend ? backend.yAxisFromZero : null
        setTicks(axisX, xTicks)
        setTicks(axisY, yTicks)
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
