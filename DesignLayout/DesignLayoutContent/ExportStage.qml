import QtQuick

// Off-screen card that renders charts one at a time for "Choose charts…",
// so charts that aren't on the dashboard can be exported too (no limit).
// Each chart uses the same data, filter and sidebar columns as the dashboard,
// at one fixed card size, then is captured at 2x and handed to `exporter`.
//   stage.capture([{ id: "core.viz.line", title: "Line chart" }, ...], function () { ... })
// Results go to exporter.addCardImage(index, title, image) in list order.
// An entry with `skipIfNotApplicable: true` is left out (exporter.skipCard) when
// its backend says `applicable: false` (e.g. the US map without coordinates).
// Keep it in the window (it must be rendered) but outside the visible area.
//
// `forPdf: true` renders for the PDF: light colours (printTheme), no title row
// (the PDF prints the title and a caption as text), and a card shaped for the
// PDF's 2 x 2 grid. It is laid out small (650 x 280) and captured at 4x, so
// axis labels and legends stay readable once the chart is shrunk onto the page
// (2600 x 1120 px). Each chart's settings go to the exporter as its caption
// ("X: date · Y: price", "Grouped by region · Rows", ...).
Item {
    id: stage
    property bool forPdf: false
    // PNG: same size as a dashboard card, at 2x (2288 x 1300).
    width: forPdf ? 650 : 1144
    height: forPdf ? 280 : 650

    property real scale2x: forPdf ? 4 : 2
    property var queue: []
    property int index: -1
    property var finished: null
    readonly property bool running: index >= 0

    function capture(charts, onFinished) {
        queue = charts
        finished = onFinished
        index = -1
        next()
    }

    function next() {
        index += 1
        if (index >= queue.length) {
            const done = finished
            index = -1
            queue = []
            finished = null
            view.pluginId = ""
            if (done)
                done()
            return
        }
        card.title = queue[index].title
        card.tag = queue[index].tag || ""
        view.pluginId = ""          // unload the previous chart first
        view.pluginId = queue[index].id
        waitForChart.restart()
    }

    function grab() {
        const i = index
        const title = queue[i].title
        if (queue[i].skipIfNotApplicable && view.backend
                && view.backend.applicable === false) {
            exporter.skipCard(i)
            next()
            return
        }
        if (!view.ready) {           // plugin missing or failed to load
            exporter.addCardImage(i, title, null)
            next()
            return
        }
        const caption = stage.captionFor(view.backend)
        const started = card.grabToImage(function (result) {
            exporter.addCardImage(i, title, result.image, caption)
            next()
        }, Qt.size(Math.round(card.width * stage.scale2x), Math.round(card.height * stage.scale2x)))
        if (!started) {
            exporter.addCardImage(i, title, null)
            next()
        }
    }

    // A chart's settings in one line, from whatever its backend exposes.
    function captionFor(b) {
        if (!b)
            return ""
        const parts = []
        if ("latColumn" in b) {                       // US map
            if (b.latColumn !== "" && b.lonColumn !== "")
                parts.push(qsTr("Latitude: %1").arg(b.latColumn), qsTr("Longitude: %1").arg(b.lonColumn))
            if ("pointCount" in b)
                parts.push(qsTr("%1 points").arg(b.pointCount))
            if (b.labelColumn !== undefined && b.labelColumn !== "")
                parts.push(qsTr("Labels: %1").arg(b.labelColumn))
        } else if ("groupColumn" in b) {               // pie
            parts.push(qsTr("Grouped by %1").arg(b.groupColumn))
            parts.push(qsTr("Slice size: %1").arg(b.valueName))
            if (b.highlight >= 0)
                parts.push(qsTr("All %1 groups shown, %2 pulled out").arg(b.groupColumn)
                           .arg(b.labels[b.highlight]))
        } else if ("binCount" in b) {                 // histogram
            parts.push(qsTr("Values: %1").arg(b.yColumn))
            parts.push(b.bins > 0 ? qsTr("%1 bins").arg(b.binCount)
                                  : qsTr("%1 bins (automatic)").arg(b.binCount))
        } else {                                        // line, bar, area, scatter
            if ("xColumn" in b && b.xColumn !== "")
                parts.push(qsTr("X: %1").arg(b.xColumn))
            if ("yColumn" in b && b.yColumn !== "")
                parts.push(qsTr("Y: %1").arg(b.yColumn))
        }
        return parts.join("  ·  ")
    }

    // Charts build their series when the backend arrives; give them a few
    // frames to lay out and draw before capturing.
    Timer {
        id: waitForChart
        interval: 350
        onTriggered: stage.grab()
    }

    DashboardCard {
        id: card
        anchors.fill: parent
        printTheme: stage.forPdf
        showHeader: !stage.forPdf

        PluginView {
            id: view
            printTheme: stage.forPdf
        }
    }
}
