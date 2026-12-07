import QtQuick
import QtCharts

// Donut chart: share of rows (or of the Y total) per category of a text
// column. The 7 largest groups get a slice; the rest are merged into "Other".
// When it groups by the filter column it shows every group (all rows, so the
// filtered group can be compared with the rest) and pulls out the filtered one.
// An Insights line under the chart says what is shown ("Northeast: 11 of 62
// rows (18%)"); "Show more" opens the details. In exports (`exporting`) the
// pickers and the button are hidden; the one-line insight stays.
// The dashboard sets `backend` (a PieBackend) when it loads this file.
Item {
    id: root
    anchors.fill: parent

    // Light colours while the chart is captured for a PDF (set by PluginView).
    property bool printTheme: false
    readonly property QtObject theme: QtObject {
        readonly property color border: root.printTheme ? "#c5ccd1" : "#3a4348"
        readonly property color faint: root.printTheme ? "#8a9399" : "#5a6369"
        readonly property color faint2: root.printTheme ? "#aab2b8" : "#4a5358"
        readonly property color hover: root.printTheme ? "#eef1f3" : "#22292d"
        readonly property color muted2: root.printTheme ? "#4a5358" : "#aab2b8"
        readonly property color panel: root.printTheme ? "#ffffff" : "#151a1d"
        readonly property color surface: root.printTheme ? "#ffffff" : "#1b2023"
        readonly property color text: root.printTheme ? "#1b2023" : "#e6e8ea"
        readonly property color text2: root.printTheme ? "#2a3034" : "#c9ced2"
    }

    property QtObject backend
    // Click a slice: filter the dashboard to it; click it again to clear.
    signal filterRequested(string column, string value)
    // Set by the dashboard while it captures the chart for an export.
    property bool exporting: false

    // Not called `palette`: that name is taken by Item (Qt 6.12 warns).
    readonly property var sliceColors: ["#4f9a86", "#c0874f", "#5b8cc4", "#b46aa8",
                                    "#c9b458", "#6aa86f", "#c4655b"]
    readonly property color otherColor: root.theme.faint2

    // Number for the insights / legend; "" for anything that isn't a number
    // (e.g. a group index that doesn't exist any more).
    function fmt(v) {
        if (typeof v !== "number" || !isFinite(v))
            return ""
        return Number(v.toPrecision(5)).toLocaleString(Qt.locale(), "f",
                                                       Number.isInteger(v) ? 0 : 2)
    }

    // Slice colours: the 7 palette colours, then evenly spread muted hues
    // (golden-angle steps), so neighbouring slices never repeat a colour.
    function colorAt(i) {
        if (i < sliceColors.length)
            return sliceColors[i]
        return Qt.hsla((i * 0.381966) % 1.0, 0.38, 0.56, 1.0)
    }

    // Legend: the largest few groups; the rest are summed in one line.
    readonly property int legendRows: 7

    function reload() {
        clearHover()
        pie.clear()
        const b = root.backend
        if (!b)
            return
        for (let i = 0; i < b.labels.length; ++i) {
            const share = b.total > 0 ? Math.round(b.values[i] / b.total * 100) : 0
            const slice = pie.append(qsTr("%1  %2%").arg(b.labels[i]).arg(share), b.values[i])
            const isOther = b.hasOther && i === b.labels.length - 1
            slice.color = isOther ? root.otherColor : root.colorAt(i)
            slice.borderColor = root.theme.surface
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
        visible: root.backend && root.backend.groupOptions.length > 0 && !root.exporting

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
        anchors.right: legendColumn.visible ? legendColumn.left : parent.right
        anchors.bottom: insights.visible ? insights.top : parent.bottom

        antialiasing: true
        backgroundColor: "transparent"
        plotAreaColor: "transparent"
        margins.top: 0
        margins.bottom: 0
        margins.left: 0
        margins.right: 0
        legend.visible: false   // our own legend (legendColumn): top groups + "N more"

        PieSeries {
            id: pie
            size: 0.85
            holeSize: 0.5

            onClicked: function(slice) {
                if (root.exporting || !root.backend)
                    return
                for (let i = 0; i < pie.count; ++i) {
                    if (pie.at(i) !== slice)
                        continue
                    const v = root.backend.filterValueAt(i)
                    if (v !== undefined)
                        root.filterRequested(root.backend.groupColumn, v)
                    return
                }
            }

            // Hover: outline the slice and show its numbers.
            onHovered: function(slice, state) {
                let index = -1
                for (let i = 0; i < pie.count; ++i)
                    if (pie.at(i) === slice)
                        index = i
                if (state && !root.exporting && root.backend && index >= 0) {
                    root.hoverIndex = index
                    root.hoverInfo = root.backend.sliceInfo(index)
                    slice.borderColor = root.theme.text
                    slice.borderWidth = 3
                } else {
                    slice.borderColor = root.theme.surface
                    slice.borderWidth = 2
                    if (index === root.hoverIndex)
                        root.clearHover()
                }
            }
        }

        // Positions in chart coordinates (see root.hoverPos).
        HoverHandler {
            enabled: !root.exporting
            cursorShape: root.hoverIndex >= 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
            onPointChanged: root.hoverPos = Qt.point(chart.x + point.position.x, chart.y + point.position.y)
            onHoveredChanged: if (!hovered) root.clearHover()
        }
    }

    // ---------------- Legend: the largest groups, then "+ N more" ----------------
    Column {
        id: legendColumn
        readonly property var b: root.backend
        readonly property int n: b ? b.labels.length : 0
        readonly property int shown: Math.min(n, root.legendRows)
        anchors.right: parent.right
        anchors.rightMargin: 16
        anchors.verticalCenter: chart.verticalCenter
        width: Math.min(220, root.width * 0.38)
        spacing: 6
        visible: n > 0

        Repeater {
            model: legendColumn.shown
            Row {
                required property int index
                spacing: 8
                width: legendColumn.width
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 8
                    height: 8
                    radius: 1
                    color: legendColumn.b.hasOther && index === legendColumn.n - 1
                           ? root.otherColor : root.colorAt(index)
                }
                Text {
                    width: parent.width - 16
                    text: legendColumn.b.labels[index] + "  " + root.share(legendColumn.b.values[index]) + "%"
                    color: root.theme.muted2
                    font.pixelSize: 11
                    font.bold: index === legendColumn.b.highlight
                    elide: Text.ElideRight
                }
            }
        }

        // Everything past the top few, summed (the slices themselves stay separate).
        Text {
            readonly property int rest: legendColumn.n - legendColumn.shown
            readonly property real restValue: {
                let sum = 0
                for (let i = legendColumn.shown; i < legendColumn.n; ++i)
                    sum += legendColumn.b.values[i]
                return sum
            }
            visible: rest > 0
            leftPadding: 16
            text: qsTr("+ %1 more  %2%").arg(rest).arg(root.share(restValue))
            color: root.theme.faint
            font.pixelSize: 11
        }
    }

    // ---------------- Hover ----------------
    property int hoverIndex: -1
    property var hoverInfo: ({})
    property point hoverPos: Qt.point(0, 0)
    function clearHover() {
        hoverIndex = -1
        hoverInfo = ({})
    }
    onExportingChanged: clearHover()

    Rectangle {
        visible: root.hoverIndex >= 0 && !root.exporting
        z: 20
        x: Math.max(4, Math.min(root.hoverPos.x + 14, root.width - width - 4))
        y: Math.max(4, Math.min(root.hoverPos.y + 14, root.height - height - 4))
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
                text: root.hoverInfo.title || ""
                color: "#e6e8ea"
                font.pixelSize: 12
                font.bold: true
            }
            Repeater {
                model: root.hoverInfo.lines || []
                Text {
                    required property string modelData
                    text: modelData
                    color: "#8a9399"
                    font.pixelSize: 11
                }
            }
            Text {
                readonly property bool clickable: root.hoverIndex >= 0 && root.backend !== null
                                                  && root.backend.filterValueAt(root.hoverIndex) !== undefined
                visible: clickable
                text: root.backend && root.hoverIndex === root.backend.highlight
                      ? qsTr("Click to clear the filter") : qsTr("Click to filter the dashboard")
                color: "#4f9a86"
                font.pixelSize: 11
                font.italic: true
            }
        }
    }

    // ---------------- Insights ----------------
    readonly property bool showsAllGroups: backend !== null && backend.highlight >= 0
    // "rows", or "total" when slices are sums of the Y column.
    readonly property string unitName: backend && backend.sumsY
                                       ? qsTr("total (%1)").arg(backend.valueName) : qsTr("rows")
    property bool insightsOpen: false

    function share(v) {
        const b = root.backend
        return b && b.total > 0 ? Math.round(v / b.total * 100) : 0
    }
    // Index of the largest / smallest real group ("Other" is left out).
    function extremeIndex(largest) {
        const b = root.backend
        if (!b)
            return -1
        const n = b.hasOther ? b.labels.length - 1 : b.labels.length
        let best = -1
        for (let i = 0; i < n; ++i) {
            if (best < 0 || (largest ? b.values[i] > b.values[best] : b.values[i] < b.values[best]))
                best = i
        }
        return best
    }
    function groupLine(i) {
        const b = root.backend
        return qsTr("%1: %2 (%3%)").arg(b.labels[i]).arg(root.fmt(b.values[i])).arg(root.share(b.values[i]))
    }

    // One line, always shown (also in exports).
    readonly property string headline: {
        const b = root.backend
        if (!b || pie.count === 0)
            return ""
        const unit = root.unitName
        if (root.showsAllGroups) {
            const v = b.values[b.highlight]
            return qsTr("%1: %2 of %3 %4 (%5%)").arg(b.labels[b.highlight]).arg(root.fmt(v))
                       .arg(root.fmt(b.total)).arg(unit).arg(root.share(v))
        }
        const top = root.extremeIndex(true)
        return top < 0 ? "" : qsTr("Largest: %1 of %2 %3").arg(root.groupLine(top))
                                                        .arg(root.fmt(b.total)).arg(unit)
    }

    // Shown by "Show more".
    readonly property var details: {
        const b = root.backend
        if (!b || pie.count === 0)
            return []
        const groups = b.hasOther ? b.labels.length - 1 : b.labels.length
        const out = [qsTr("Total: %1 %2 across %3 %4 groups")
                         .arg(root.fmt(b.total)).arg(root.unitName)
                         .arg(groups + (b.hasOther ? "+" : "")).arg(b.groupColumn)]
        const top = root.extremeIndex(true)
        const low = root.extremeIndex(false)
        if (top >= 0)
            out.push(qsTr("Largest: %1").arg(root.groupLine(top)))
        if (low >= 0 && low !== top)
            out.push(qsTr("Smallest: %1").arg(root.groupLine(low)))
        if (b.hasOther)
            out.push(qsTr("Smaller groups are merged into %1").arg(root.groupLine(b.labels.length - 1)))
        if (root.showsAllGroups)
            out.push(qsTr("The filter keeps only %1, but the pie shows every %2 so it can be "
                          + "compared with the rest; %1 is pulled out.")
                         .arg(b.labels[b.highlight]).arg(b.groupColumn))
        return out
    }

    Item {
        id: insights
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        height: 28
        visible: root.headline !== ""

        Text {
            id: headlineText
            anchors.left: parent.left
            anchors.right: moreButton.visible ? moreButton.left : parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            text: root.headline
            color: root.showsAllGroups
                   ? root.sliceColors[Math.max(0, root.backend.highlight) % root.sliceColors.length]
                   : root.theme.muted2
            font.pixelSize: 11
            elide: Text.ElideRight
        }

        Rectangle {
            id: moreButton
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: !root.exporting && root.details.length > 0
            width: moreLabel.implicitWidth + 16
            height: 22
            radius: 3
            color: moreMouse.containsMouse ? root.theme.hover : "transparent"
            border.color: root.insightsOpen ? "#4f9a86" : root.theme.border

            Text {
                id: moreLabel
                anchors.centerIn: parent
                text: root.insightsOpen ? qsTr("Show less ▴") : qsTr("Show more ▾")
                color: root.theme.text2
                font.pixelSize: 11
            }

            MouseArea {
                id: moreMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.insightsOpen = !root.insightsOpen
            }
        }
    }

    // Details panel over the chart, above the Insights line.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: insights.top
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        visible: root.insightsOpen && !root.exporting && root.details.length > 0
        height: detailColumn.implicitHeight + 16
        radius: 4
        color: root.theme.panel
        border.color: root.theme.border
        z: 10

        Column {
            id: detailColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 8
            spacing: 4

            Text {
                text: qsTr("Insights")
                color: root.theme.text
                font.pixelSize: 12
                font.bold: true
            }

            Repeater {
                model: root.details
                Text {
                    width: detailColumn.width
                    text: "• " + modelData
                    color: root.theme.muted2
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
            }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: pie.count === 0
        text: !root.backend || root.backend.rowCount === 0 ? qsTr("Load a dataset to see this chart")
              : root.backend.groupOptions.length === 0 ? qsTr("No text column to group by")
              : qsTr("Nothing to show for this column")
        color: root.theme.faint
        font.pixelSize: 13
    }

    Connections {
        target: root.backend
        function onChanged() { root.reload() }
    }

    onBackendChanged: reload()
}
