import QtQuick
import QtQuick.Controls
import QtCharts

// Histogram of the Y column: how many rows fall in each value range.
// The bars are one outline drawn by C++ (backend.fillSeries) on a real number
// axis, so the X labels are values, not one label per bar.
// The slider changes the number of bins; "Auto" goes back to the default.
// The dashboard sets `backend` (a HistogramBackend) when it loads this file.
Item {
    id: root
    anchors.fill: parent

    // Light colours while the chart is captured for a PDF (set by PluginView).
    property bool printTheme: false
    readonly property QtObject theme: QtObject {
        readonly property color axis: root.printTheme ? "#b9c1c6" : "#2a3034"
        readonly property color border2: root.printTheme ? "#d5dadd" : "#2f383d"
        readonly property color faint: root.printTheme ? "#8a9399" : "#5a6369"
        readonly property color grid: root.printTheme ? "#e6e9eb" : "#262c30"
        readonly property color hover: root.printTheme ? "#eef1f3" : "#22292d"
        readonly property color muted: root.printTheme ? "#5a6369" : "#8a9399"
        readonly property color text: root.printTheme ? "#1b2023" : "#e6e8ea"
    }

    property QtObject backend
    // Set by the dashboard while it captures the chart for an export.
    property bool exporting: false
    readonly property var hist: backend
        ? { counts: backend.counts, edges: backend.edges, labels: backend.labels,
            maxCount: backend.maxCount, bins: backend.binCount }
        : { counts: [], edges: [], labels: [], maxCount: 0, bins: 0 }

    // Whole-number Y axis for counts: the smallest step of 1, 2 or 5 x 10^k
    // that needs at most 5 steps, e.g. 3 -> 0..3 by 1, 23 -> 0..25 by 5.
    function countAxis(maxCount) {
        const target = Math.max(1, maxCount)
        for (let scale = 1; ; scale *= 10) {
            for (const m of [1, 2, 5]) {
                const step = m * scale
                const steps = Math.ceil(target / step)
                if (steps <= 5)
                    return { max: steps * step, ticks: steps + 1 }
            }
        }
    }
    readonly property var yAxis: countAxis(hist.maxCount)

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
        xTicks = root.backend ? root.backend.xAxis : null
        setTicks(axisX, xTicks)
        if (root.backend)
            root.backend.fillSeries(outline)
        clearHover()
    }

    ChartView {
        id: chart
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: controls.visible ? controls.top : parent.bottom

        legend.visible: false
        antialiasing: true
        backgroundColor: "transparent"
        plotAreaColor: "transparent"
        margins.top: 4
        margins.bottom: 20   // room for the X axis title
        margins.left: 22     // room for the Y axis title
        margins.right: 4

        // Positions are in chart coordinates (see root.updateHover).
        HoverHandler {
            enabled: !root.exporting
            onPointChanged: root.updateHover(point.position)
            onHoveredChanged: if (!hovered) root.clearHover()
        }

        // Round value ticks with short labels ("2M"), set in reload().
        CategoryAxis {
            id: axisX
            labelsPosition: CategoryAxis.AxisLabelsPositionOnValue
            labelsColor: root.theme.muted
            labelsFont.pixelSize: 10
            gridVisible: false
            color: root.theme.axis
        }

        ValueAxis {
            id: axisY
            min: 0
            max: root.yAxis.max
            tickCount: root.yAxis.ticks
            labelFormat: "%d"
            labelsColor: root.theme.muted
            labelsFont.pixelSize: 10
            gridLineColor: root.theme.grid
            color: root.theme.axis
        }

        AreaSeries {
            id: bars
            axisX: axisX
            axisY: axisY
            color: "#b34f9a86"       // teal at 70% opacity
            borderColor: "#4f9a86"
            borderWidth: 1
            upperSeries: LineSeries { id: outline }
        }

        Text {
            anchors.centerIn: parent
            visible: root.hist.bins === 0
            text: qsTr("Load a dataset to see this chart")
            color: root.theme.faint
            font.pixelSize: 13
        }
    }

    // ---------------- Axis titles: Y on the left (turned), X along the bottom ----------------
    // With the axis unit when the numbers are big: "population (millions)".
    property var xTicks: null
    Text {
        text: root.backend ? qsTr("Rows") : ""
        visible: text !== ""
        color: root.theme.muted
        font.pixelSize: 11
        width: Math.min(implicitWidth, chart.plotArea.height)
        elide: Text.ElideRight
        rotation: -90
        x: chart.x + 10 - width / 2
        y: chart.y + chart.plotArea.y + chart.plotArea.height / 2 - height / 2
    }
    Text {
        text: root.backend ? (root.xTicks && root.xTicks.unit ? root.backend.yColumn + " (" + root.xTicks.unit + ")" : root.backend.yColumn) : ""
        visible: text !== ""
        color: root.theme.muted
        font.pixelSize: 11
        width: Math.min(implicitWidth, chart.plotArea.width)
        elide: Text.ElideRight
        horizontalAlignment: Text.AlignHCenter
        x: chart.x + chart.plotArea.x + chart.plotArea.width / 2 - width / 2
        y: chart.y + chart.height - height - 1
    }

    // ---------------- Hover: bin under the cursor -> highlight + tooltip ----------------
    property int hoverBin: -1
    property var hoverInfo: ({})
    property point hoverPos: Qt.point(0, 0)
    function updateHover(pos) {
        if (!root.backend || root.exporting || pos.x < chart.plotArea.x || pos.y < chart.plotArea.y
                || pos.x > chart.plotArea.x + chart.plotArea.width
                || pos.y > chart.plotArea.y + chart.plotArea.height) {
            clearHover()
            return
        }
        const i = root.backend.binAt(chart.mapToValue(pos, bars).x)
        if (i !== hoverBin) {
            hoverBin = i
            hoverInfo = i >= 0 ? root.backend.binInfo(i) : ({})
        }
        hoverPos = Qt.point(chart.x + pos.x, chart.y + pos.y)
    }
    function clearHover() {
        hoverBin = -1
        hoverInfo = ({})
    }
    onExportingChanged: clearHover()

    // The hovered bin, outlined.
    Rectangle {
        readonly property var e: root.hist.edges
        readonly property point topLeft: root.hoverBin >= 0
            ? chart.mapToPosition(Qt.point(e[root.hoverBin], root.hist.counts[root.hoverBin]), bars) : Qt.point(0, 0)
        readonly property point bottomRight: root.hoverBin >= 0
            ? chart.mapToPosition(Qt.point(e[root.hoverBin + 1], 0), bars) : Qt.point(0, 0)
        visible: root.hoverBin >= 0
        x: chart.x + topLeft.x
        y: chart.y + topLeft.y
        width: bottomRight.x - topLeft.x
        height: bottomRight.y - topLeft.y
        color: "#304f9a86"
        border.color: root.theme.text
        border.width: 1.5
    }

    Rectangle {
        visible: root.hoverBin >= 0
        z: 20
        x: Math.max(4, Math.min(root.hoverPos.x + 14, root.width - width - 4))
        y: Math.max(4, Math.min(root.hoverPos.y + 14, root.height - height - 4))
        width: tipColumn.implicitWidth + 18
        height: tipColumn.implicitHeight + 12
        radius: 4
        color: root.theme.hover
        border.color: root.theme.border2

        Column {
            id: tipColumn
            anchors.centerIn: parent
            spacing: 3
            Text {
                text: root.hoverInfo.title || ""
                color: root.theme.text
                font.pixelSize: 12
                font.bold: true
            }
            Repeater {
                model: root.hoverInfo.lines || []
                Text {
                    required property string modelData
                    text: modelData
                    color: root.theme.muted
                    font.pixelSize: 11
                }
            }
        }
    }

    Row {
        id: controls
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        height: 32
        spacing: 10
        visible: root.hist.bins > 0 && !root.exporting

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Bins")
            color: root.theme.muted
            font.pixelSize: 11
        }

        Slider {
            id: binSlider
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(80, controls.width - 160)
            from: 3
            to: 60
            stepSize: 1
            snapMode: Slider.SnapAlways
            value: root.backend ? (root.backend.bins > 0 ? root.backend.bins
                                                         : root.backend.autoBins) : 3
            onMoved: root.backend.bins = value
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.hist.bins
            color: root.theme.text
            font.pixelSize: 11
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            readonly property bool manual: root.backend && root.backend.bins > 0
            text: manual ? qsTr("Auto") : qsTr("(auto)")
            color: manual
                   ? (autoMouse.containsMouse ? root.theme.text : "#4f9a86") : root.theme.faint
            font.pixelSize: 11

            MouseArea {
                id: autoMouse
                anchors.fill: parent
                enabled: parent.manual
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.backend.bins = 0
            }
        }
    }

    Connections {
        target: root.backend
        function onChanged() { root.reload() }
    }

    onBackendChanged: reload()
}
