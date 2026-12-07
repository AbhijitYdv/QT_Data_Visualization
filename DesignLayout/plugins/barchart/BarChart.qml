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
        readonly property color text2: chart.printTheme ? "#2a3034" : "#c9ced2"
    }

    property QtObject backend

    anchors.fill: parent
    legend.visible: false
    antialiasing: true
    backgroundColor: "transparent"
    plotAreaColor: "transparent"
    margins.top: 30   // room for the options toolbar
    margins.bottom: 36   // room for our category labels and the X axis title
    margins.left: 22     // room for the Y axis title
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
            labelsVisible: false   // drawn below by barLabels (no "…" with many bars)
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
        text: chart.backend ? chart.backend.emptyReason : qsTr("Load a dataset to see this chart")
        color: chart.theme.faint
        font.pixelSize: 13
    }

    // ---------------- Category labels under the bars ----------------
    // Every Nth one when there are many bars (about 64 px each), so labels stay
    // readable instead of all turning into "…".
    readonly property int barCount: backend ? backend.values.length : 0
    readonly property real slotWidth: barCount > 0 ? plotArea.width / barCount : 0
    readonly property int labelEvery: barCount > 0 ? Math.max(1, Math.ceil(64 / Math.max(1, slotWidth))) : 1

    Repeater {
        model: chart.barCount
        Text {
            required property int index
            visible: index % chart.labelEvery === 0
            text: chart.backend ? chart.backend.displayLabels[index] : ""
            color: chart.theme.muted
            font.pixelSize: 10
            width: Math.min(implicitWidth, chart.slotWidth * chart.labelEvery - 4)
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            x: chart.plotArea.x + chart.slotWidth * (index + 0.5) - width / 2
            y: chart.plotArea.y + chart.plotArea.height + 4
        }
    }

    // ---------------- Value on each bar ("1.55M", "38K") ----------------
    // So small bars next to a big one can still be read. Only with room for them.
    readonly property bool showValues: barCount > 0 && barCount <= 24 && slotWidth >= 26

    Repeater {
        model: chart.showValues ? chart.barCount : 0
        Text {
            required property int index
            readonly property real value: chart.backend ? chart.backend.values[index] : 0
            // plotArea in the expression so it follows resizes.
            readonly property real tipY: chart.plotArea.height >= 0
                ? chart.mapToPosition(Qt.point(index, value), series).y : 0
            text: chart.backend ? chart.backend.valueLabels[index] : ""
            color: chart.theme.text2
            font.pixelSize: 10
            x: chart.plotArea.x + chart.slotWidth * (index + 0.5) - width / 2
            y: value >= 0 ? tipY - height - 1 : tipY + 1
        }
    }

    // ---------------- View options: toolbar (top right), stored per chart type ----------------
    // `options` comes from pluginManager (through PluginView); changes go back
    // with optionChanged, so exports of this chart use the same settings.
    property var options: ({})
    signal optionChanged(string key, var value)
    function applyOptions() {
        if (backend && "sortByValue" in backend && backend.sortByValue !== (options.sortByValue === true))
            backend.sortByValue = options.sortByValue === true
        if (backend && "logY" in backend && backend.logY !== (options.logY === true))
            backend.logY = options.logY === true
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
            { key: "sortByValue", label: qsTr("Largest first") },
            { key: "logY", label: qsTr("Log scale") },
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
                ? chart.mapToPosition(Qt.point(chart.backend.minX, modelData.value), series).y : 0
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
    property var yTicks: null
    Text {
        text: chart.backend ? (chart.yTicks && chart.yTicks.unit ? chart.backend.yTitle + " (" + chart.yTicks.unit + ")" : chart.backend.yTitle) : ""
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
        text: chart.backend ? (chart.backend.xUnit ? chart.backend.xTitle + " (" + chart.backend.xUnit + ")" : chart.backend.xTitle) : ""
        visible: text !== ""
        color: chart.theme.muted
        font.pixelSize: 11
        width: Math.min(implicitWidth, chart.plotArea.width)
        elide: Text.ElideRight
        horizontalAlignment: Text.AlignHCenter
        x:  chart.plotArea.x + chart.plotArea.width / 2 - width / 2
        y:  chart.height - height - 1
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
        yTicks = backend ? backend.yAxisFromZero : null
        setTicks(axisY, yTicks)
    }

    Connections {
        target: chart.backend
        function onChanged() { chart.reload() }
    }

    onBackendChanged: { applyOptions(); reload() }
    Component.onCompleted: reload()
}
