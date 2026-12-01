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
    margins.top: 30   // room for the options toolbar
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
        text: chart.backend ? chart.backend.emptyReason : qsTr("Load a dataset to see this chart")
        color: chart.theme.faint
        font.pixelSize: 13
    }

    // ---------------- View options: toolbar (top right), stored per chart type ----------------
    // `options` comes from pluginManager (through PluginView); changes go back
    // with optionChanged, so exports of this chart use the same settings.
    property var options: ({})
    signal optionChanged(string key, var value)
    function applyOptions() {
        // (reference lines are drawn by the view, nothing to pass on)
    }
    onOptionsChanged: applyOptions()

    Row {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.rightMargin: 8
        anchors.topMargin: 4
        spacing: 6
        z: 10
        visible: !chart.exporting && chart.backend !== null
        Repeater {
            model: [
            { key: "refLines", label: qsTr("Average & median") }
            ]
            Rectangle {
                required property var modelData
                readonly property bool on: chart.options[modelData.key] === true
                width: chipLabel.implicitWidth + 16
                height: 20
                radius: 10
                color: on ? "#1f2d29" : (chipMouse.containsMouse ? "#22292d" : "transparent")
                border.color: on ? "#4f9a86" : "#3a4348"
                Text {
                    id: chipLabel
                    anchors.centerIn: parent
                    text: modelData.label
                    color: parent.on ? "#e6e8ea" : "#8a9399"
                    font.pixelSize: 10
                }
                MouseArea {
                    id: chipMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: chart.optionChanged(modelData.key, !parent.on)
                }
            }
        }
    }

    // Values a log scale can't show (0 or below), under the toolbar.
    Text {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.rightMargin: 10
        anchors.topMargin: 26
        visible: chart.backend !== null && chart.backend.logY && chart.backend.logSkipped > 0
        text: chart.backend ? qsTr("%1 values ≤ 0 not shown (log scale)").arg(chart.backend.logSkipped) : ""
        color: chart.theme.muted
        font.pixelSize: 10
    }

    // ---------------- Average and median lines (dashed, labelled at the right) ----------------
    Repeater {
        model: chart.options.refLines === true && chart.backend ? chart.backend.refLines : []
        Item {
            required property var modelData
            required property int index
            // plotArea in the expression so the line follows resizes.
            readonly property real lineY: chart.plotArea.height >= 0
                ? chart.mapToPosition(Qt.point(chart.backend.minX, modelData.value), chart.hoverSeries).y : 0
            readonly property color tint: index === 0 ? "#c9b458" : "#b46aa8"
            visible: isFinite(lineY) && lineY >= chart.plotArea.y && lineY <= chart.plotArea.y + chart.plotArea.height
            x: chart.plotArea.x
            y: lineY
            width: chart.plotArea.width
            z: 5

            Row {
                spacing: 4
                Repeater {
                    model: Math.max(0, Math.floor(parent.parent.width / 8))
                    Rectangle { width: 4; height: 1.5; color: tint }
                }
            }
            Text {
                anchors.right: parent.right
                anchors.bottom: parent.top
                anchors.bottomMargin: 1
                text: modelData.label
                color: tint
                font.pixelSize: 10
            }
        }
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

    onBackendChanged: { applyOptions(); reload() }
}
