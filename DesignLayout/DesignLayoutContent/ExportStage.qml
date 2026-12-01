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
Item {
    id: stage
    // Same size as a dashboard card (gives 2288 x 1300 PNGs at 2x).
    width: 1144
    height: 650

    property real scale2x: 2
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
        const started = card.grabToImage(function (result) {
            exporter.addCardImage(i, title, result.image)
            next()
        }, Qt.size(Math.round(card.width * stage.scale2x), Math.round(card.height * stage.scale2x)))
        if (!started) {
            exporter.addCardImage(i, title, null)
            next()
        }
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

        PluginView {
            id: view
        }
    }
}
