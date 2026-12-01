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

    property QtObject backend
    // Set by the dashboard while it captures the chart for an export.
    property bool exporting: false
    readonly property var hist: backend
        ? { counts: backend.counts, edges: backend.edges, labels: backend.labels,
            maxCount: backend.maxCount, bins: backend.binCount }
        : { counts: [], edges: [], labels: [], maxCount: 0, bins: 0 }
    property string hoverText: ""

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
        setTicks(axisX, root.backend ? root.backend.xAxis : null)
        if (root.backend)
            root.backend.fillSeries(outline)
        root.hoverText = ""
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
        margins.bottom: 4
        margins.left: 4
        margins.right: 4

        // Round value ticks with short labels ("2M"), set in reload().
        CategoryAxis {
            id: axisX
            labelsPosition: CategoryAxis.AxisLabelsPositionOnValue
            labelsColor: "#8a9399"
            labelsFont.pixelSize: 10
            gridVisible: false
            color: "#2a3034"
        }

        ValueAxis {
            id: axisY
            min: 0
            max: root.yAxis.max
            tickCount: root.yAxis.ticks
            labelFormat: "%d"
            labelsColor: "#8a9399"
            labelsFont.pixelSize: 10
            gridLineColor: "#262c30"
            color: "#2a3034"
        }

        AreaSeries {
            id: bars
            axisX: axisX
            axisY: axisY
            color: "#b34f9a86"       // teal at 70% opacity
            borderColor: "#4f9a86"
            borderWidth: 1
            upperSeries: LineSeries { id: outline }

            onHovered: function(point, state) {
                if (!state) {
                    root.hoverText = ""
                    return
                }
                const e = root.hist.edges
                for (let i = 0; i + 1 < e.length; ++i) {
                    if (point.x >= e[i] && (point.x < e[i + 1] || i + 2 === e.length)) {
                        const n = root.hist.counts[i]
                        root.hoverText = qsTr("%1: %2 rows").arg(root.hist.labels[i]).arg(n)
                        return
                    }
                }
            }
        }

        Text {
            anchors.centerIn: parent
            visible: root.hist.bins === 0
            text: qsTr("Load a dataset to see this chart")
            color: "#5a6369"
            font.pixelSize: 13
        }
    }

    // Hovered bin, top right of the plot
    Rectangle {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 8
        visible: root.hoverText !== ""
        width: hoverLabel.implicitWidth + 16
        height: hoverLabel.implicitHeight + 10
        radius: 4
        color: "#22292d"
        border.color: "#2f383d"

        Text {
            id: hoverLabel
            anchors.centerIn: parent
            text: root.hoverText
            color: "#e6e8ea"
            font.pixelSize: 11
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
            color: "#8a9399"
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
            color: "#e6e8ea"
            font.pixelSize: 11
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            readonly property bool manual: root.backend && root.backend.bins > 0
            text: manual ? qsTr("Auto") : qsTr("(auto)")
            color: manual
                   ? (autoMouse.containsMouse ? "#e6e8ea" : "#4f9a86") : "#5a6369"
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
