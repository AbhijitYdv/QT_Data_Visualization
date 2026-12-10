import QtQuick
import QtCharts

// Heatmap
ChartView {
    id: chart

    // Theme
    property bool printTheme: false
    readonly property QtObject theme: QtObject {
        readonly property color axis: chart.printTheme ? "#b9c1c6" : "#2a3034"
        readonly property color faint: chart.printTheme ? "#8a9399" : "#5a6369"
        readonly property color grid: chart.printTheme ? "#e6e9eb" : "#262c30"
        readonly property color muted: chart.printTheme ? "#5a6369" : "#8a9399"
    }

    // Properties
    property QtObject backend
    readonly property bool isDate: backend ? backend.xIsDate : false
    property var options: ({})
    signal optionChanged(string key, var value)
    property bool exporting: false

    // Layout
    anchors.fill: parent
    legend.visible: false
    antialiasing: true
    backgroundColor: "transparent"
    plotAreaColor: "transparent"
    margins.top: 30
    margins.bottom: 20
    margins.left: 22
    margins.right: 4

    // Axes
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
        gridVisible: false
        color: chart.theme.axis
    }

    CategoryAxis {
        id: axisY
        labelsPosition: CategoryAxis.AxisLabelsPositionOnValue
        labelsColor: chart.theme.muted
        labelsFont.pixelSize: 10
        gridLineColor: chart.theme.grid
        color: chart.theme.axis
    }

    // Axis series
    ScatterSeries { axisX: axisX; axisY: axisY; color: "transparent"; borderColor: "transparent" }
    ScatterSeries { axisX: dateAxisX; axisY: axisY; color: "transparent"; borderColor: "transparent" }

    // Heat layer
    Canvas {
        id: heat
        readonly property real renderScale: 0.5
        property var pts: []
        property real xMin: 0
        property real xMax: 1
        property real yMin: 0
        property real yMax: 1

        x: chart.plotArea.x
        y: chart.plotArea.y
        width: Math.max(1, Math.ceil(chart.plotArea.width * renderScale))
        height: Math.max(1, Math.ceil(chart.plotArea.height * renderScale))
        scale: 1 / renderScale
        transformOrigin: Item.TopLeft
        smooth: true
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        // Color scale
        readonly property var heatColors: {
            const stops = [[0.0, 0, 0, 255], [0.4, 0, 0, 255], [0.5, 0, 255, 255],
                           [0.6, 0, 255, 0], [0.8, 255, 255, 0], [1.0, 255, 0, 0]]
            const out = []
            for (let i = 0; i < 256; ++i) {
                const t = i / 255
                let k = 1
                while (k < stops.length - 1 && stops[k][0] < t)
                    ++k
                const a = stops[k - 1], b = stops[k]
                const f = b[0] > a[0] ? (t - a[0]) / (b[0] - a[0]) : 0
                out.push(Math.round(a[1] + (b[1] - a[1]) * f),
                         Math.round(a[2] + (b[2] - a[2]) * f),
                         Math.round(a[3] + (b[3] - a[3]) * f))
            }
            return out
        }

        // Brush
        function makeBrush(radius) {
            const d = radius * 2
            const brush = new Float32Array(d * d)
            for (let yy = 0; yy < d; ++yy) {
                for (let xx = 0; xx < d; ++xx) {
                    const dx = xx + 0.5 - radius, dy = yy + 0.5 - radius
                    const t = Math.sqrt(dx * dx + dy * dy) / radius
                    brush[yy * d + xx] = t < 1 ? (1 - t) * (1 - t) : 0
                }
            }
            return brush
        }

        // Drawing
        onPaint: drawHeat()
        function drawHeat() {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.clearRect(0, 0, width, height)
            const w = Math.floor(width), h = Math.floor(height)
            const n = pts.length / 2
            if (n === 0 || w < 2 || h < 2 || !(xMax > xMin) || !(yMax > yMin))
                return

            // Stamp blobs
            const radius = Math.max(4, Math.round(Math.min(w, h) / 14))
            const d = radius * 2
            const brush = makeBrush(radius)
            const perPoint = Math.max(0.03, Math.min(0.5, 3 / Math.sqrt(n)))
            const acc = new Float32Array(w * h)
            const sx = w / (xMax - xMin), sy = h / (yMax - yMin)
            for (let i = 0; i < pts.length; i += 2) {
                const x0 = Math.round((pts[i] - xMin) * sx) - radius
                const y0 = Math.round(h - (pts[i + 1] - yMin) * sy) - radius
                for (let by = 0; by < d; ++by) {
                    const yy = y0 + by
                    if (yy < 0 || yy >= h)
                        continue
                    for (let bx = 0; bx < d; ++bx) {
                        const xx = x0 + bx
                        if (xx < 0 || xx >= w)
                            continue
                        const a = brush[by * d + bx] * perPoint
                        if (a > 0) {
                            const k = yy * w + xx
                            acc[k] += a * (1 - acc[k])
                        }
                    }
                }
            }

            // Color pixels
            const img = ctx.createImageData(w, h)
            const data = img.data
            const pal = heatColors
            for (let k = 0; k < acc.length; ++k) {
                const a = Math.round(acc[k] * 255)
                if (a === 0)
                    continue
                const i = k * 4, o = a * 3
                data[i] = pal[o]
                data[i + 1] = pal[o + 1]
                data[i + 2] = pal[o + 2]
                data[i + 3] = Math.min(235, 40 + a)
            }
            ctx.drawImage(img, 0, 0)
        }
    }

    Text {
        anchors.centerIn: parent
        visible: !chart.backend || chart.backend.pointCount === 0
        text: chart.backend ? chart.backend.emptyReason : qsTr("Load a dataset to see this chart")
        color: chart.theme.faint
        font.pixelSize: 13
    }

    // Axis titles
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
        x: 10 - width / 2
        y: chart.plotArea.y + chart.plotArea.height / 2 - height / 2
    }
    Text {
        text: chart.backend ? chart.withUnit(chart.backend.xTitle, chart.isDate ? null : chart.xTicks) : ""
        visible: text !== ""
        color: chart.theme.muted
        font.pixelSize: 11
        width: Math.min(implicitWidth, chart.plotArea.width)
        elide: Text.ElideRight
        horizontalAlignment: Text.AlignHCenter
        x: chart.plotArea.x + chart.plotArea.width / 2 - width / 2
        y: chart.height - height - 1
    }

    // Axis ticks
    function setTicks(axis, ticks) {
        const old = axis.categoriesLabels
        for (let i = old.length - 1; i >= 0; --i)
            axis.remove(old[i])
        const t = ticks && ticks.values ? ticks : { min: 0, max: 1, values: [0, 1], labels: ["0", "1"] }
        axis.min = t.min
        axis.max = t.max
        axis.startValue = t.min - (t.max - t.min) * 1e-6
        for (let i = 0; i < t.values.length; ++i)
            axis.append(t.labels[i], t.values[i])
    }

    // Reload
    function reload() {
        xTicks = backend ? backend.xAxis : null
        yTicks = backend ? backend.yAxis : null
        setTicks(axisX, xTicks)
        setTicks(axisY, yTicks)
        if (backend && backend.xIsDate) {
            heat.xMin = backend.minX
            heat.xMax = backend.maxX
        } else {
            heat.xMin = axisX.min
            heat.xMax = axisX.max
        }
        heat.yMin = axisY.min
        heat.yMax = axisY.max
        heat.pts = backend ? backend.densityPoints() : []
        heat.requestPaint()
    }

    Connections {
        target: chart.backend
        function onChanged() { chart.reload() }
    }

    onBackendChanged: reload()
}
